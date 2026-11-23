/*
 * Copyright 2026 Feifan He for CodeWeavers
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include "Metal.hpp"
#include "mullion_resource_initializer.hpp"
#include "mullion_bc_snorm.hpp"
#include <cstring>
#include "mullion_format.hpp"
#include "util_math.hpp"
#include <cstdint>
#include <mutex>

namespace mullion {

ResourceInitializer::ResourceInitializer(WMT::Device device) : device_(device), uploads_(device) {
  upload_queue_ = device.newCommandQueue(kResourceInitializerChunks);
  upload_queue_event_ = device.newSharedEvent();

  cpu_command_heap = malloc(kResourceInitializerCpuCommandHeapSize);
  reset();
}

ResourceInitializer::~ResourceInitializer() {
  // a committed blit retains its Metal buffer, but not the pages the upload ring owns.
  const auto submitted = current_seq_id_ - 1;
  if (cached_coherent_seq_id < submitted && !wait(submitted))
    ERR("Texture upload ", submitted, " did not complete before device teardown");
  ref_tracker.clear();
  free(cpu_command_heap);
}

uint64_t
ResourceInitializer::initWithZero(BufferAllocation *buffer, uint64_t offset, uint64_t length) {
  return retryWithFlush([&] {
    CommandTransaction tx(*this);
    if (!retainAllocation(buffer))
      return false;
    wmtcmd_blit_fillbuffer *fill = nullptr;
    if (!allocateBlit(&fill))
      return false;
    fill->type = WMTBlitCommandFillBuffer;
    fill->buffer = buffer->buffer();
    fill->offset = offset;
    fill->length = length;
    fill->value = 0;
    tx.commit();
    return true;
  });
}

// a texture's level, its texels packed: rows of texels or of a compressed format's blocks, a multisampled texel its
// samples
struct PackedLevel {
  WMTSize size;
  size_t rows, bytes_per_row, bytes_per_image, bytes;

  PackedLevel(const Texture &texture, uint32_t level) :
      size{std::max(1u, texture.width() >> level), std::max(1u, texture.height() >> level),
           std::max(1u, texture.depth() >> level)} {
    const size_t extent = BlockExtent(texture.pixelFormat());
    rows = (size.height + extent - 1) / extent;
    bytes_per_row = MTLGetTexelSize(texture.pixelFormat()) * texture.sampleCount() * ((size.width + extent - 1) / extent);
    if (__builtin_mul_overflow(bytes_per_row, rows, &bytes_per_image) ||
        __builtin_mul_overflow(bytes_per_image, size.depth, &bytes))
      throw std::bad_alloc();
  }
};

static void
CopyToLevel(
    wmtcmd_blit_copy_from_buffer_to_texture &copy, TextureAllocation *allocation, uint32_t slice, uint32_t level,
    WMTSize size, size_t bytes_per_row, size_t bytes_per_image, WMTBlitOption options = WMTBlitOptionNone
) {
  copy.type = WMTBlitCommandCopyFromBufferToTexture;
  copy.options = options;
  copy.bytes_per_row = bytes_per_row;
  copy.bytes_per_image = bytes_per_image;
  copy.size = size;
  copy.dst = allocation->texture();
  copy.slice = slice;
  copy.level = level;
  copy.origin = {0, 0, 0};
}

uint64_t
ResourceInitializer::initWithZero(
    const Texture *texture, TextureAllocation *allocation, uint32_t slice, uint32_t level
) {
  const auto planes = DepthStencilPlanarFlags(texture->pixelFormat());
  const bool is_3d = texture->textureType() == WMTTextureType3D;
  const PackedLevel packed(*texture, level);

  if (planes || texture->usage() & WMTTextureUsageRenderTarget)
    return retryWithFlush([&] {
      CommandTransaction tx(*this);
      if (!retainAllocation(allocation))
        return false;
      WMTRenderPassInfo *info = nullptr;
      if (!allocateClear(&info))
        return false;
      auto clear = [&](auto &attachment) {
        attachment.texture = allocation->texture();
        attachment.load_action = WMTLoadActionClear;
        attachment.store_action = WMTStoreActionStore;
        attachment.slice = slice;
        attachment.level = level;
      };
      info->render_target_array_length = is_3d ? packed.size.depth : 0;
      info->render_target_width = packed.size.width;
      info->render_target_height = packed.size.height;
      if (planes & 1)
        clear(info->depth), info->depth.clear_depth = 0;
      if (planes & 2)
        clear(info->stencil), info->stencil.clear_stencil = 0;
      if (!planes)
        clear(info->colors[0]), info->colors[0].clear_color = {0, 0, 0, 0};
      tx.commit();
      return true;
    });

  const auto format = texture->pixelFormat();
  const bool bc7 = format == WMTPixelFormatBC7_RGBAUnorm || format == WMTPixelFormatBC7_RGBAUnorm_sRGB;
  const bool two_channels = format == WMTPixelFormatBC5_RGUnorm || format == WMTPixelFormatBC5_RGSnorm;
  const size_t decoded_row = packed.size.width * (two_channels ? 2 : 1) * sizeof(float);
  const size_t decoded_image = decoded_row * packed.size.height;
  // A queued blit prevents the zero buffer from growing. Reserve both views before recording either copy.
  const size_t bytes = allocation->signedBC && !bc7 ? std::max<size_t>(packed.bytes, decoded_image * packed.size.depth)
                                                   : packed.bytes;
  return retryWithFlush([&] {
    WMT::Buffer zero = allocateZeroBuffer(bytes);
    if (!zero)
      return false;
    CommandTransaction tx(*this);
    if (!retainAllocation(allocation))
      return false;
    wmtcmd_blit_copy_from_buffer_to_texture *copy = nullptr;
    if (!allocateBlit(&copy))
      return false;
    copy->src = zero;
    copy->src_offset = 0;
    CopyToLevel(
        *copy, allocation, slice, level, packed.size, packed.bytes_per_row, is_3d ? packed.bytes_per_image : 0
    );
    if (allocation->signedBC) {
      if (!allocateBlit(&copy))
        return false;
      if (bc7) {
        auto *blocks = static_cast<uint8_t *>(allocateUpload(*copy, packed.bytes));
        memset(blocks, 0, packed.bytes);
        for (size_t off = 0; off < packed.bytes; off += 16)
          blocks[off] = 0x40;
        CopyToLevel(*copy, allocation, slice, level, packed.size, packed.bytes_per_row, is_3d ? packed.bytes_per_image : 0);
      } else {
        copy->src = zero;
        copy->src_offset = 0;
        CopyToLevel(*copy, allocation, slice, level, packed.size, decoded_row, is_3d ? decoded_image : 0);
      }
      copy->dst = allocation->signedBC;
    }
    tx.commit();
    return true;
  });
}

uint64_t
ResourceInitializer::initWithData(
    const Texture *texture, TextureAllocation *allocation, uint32_t slice, uint32_t level, const void *data,
    size_t row_pitch, size_t depth_pitch, uint32_t format_flags
) {
  if (texture->pixelFormat() == WMTPixelFormatDepth32Float_Stencil8)
    return initDepthStencilWithData(
        texture, allocation, slice, level, data, row_pitch, (format_flags & MTL_DXGI_FORMAT_EMULATED_D24)
    );

  const PackedLevel packed(*texture, level);
  const bool is_1d = texture->textureType() == WMTTextureType1D || texture->textureType() == WMTTextureType1DArray;
  const bool is_3d = texture->textureType() == WMTTextureType3D;
  // pitches advance the source. even a zero pitch repeats a whole row or slice (D3D11.3, 5.5).
  const size_t src_row = is_1d ? packed.bytes_per_row : row_pitch;
  const size_t src_image = is_3d ? depth_pitch : packed.bytes_per_image;

  uint64_t seq = retryWithFlush([&] {
    CommandTransaction tx(*this);
    wmtcmd_blit_copy_from_buffer_to_texture *copy = nullptr;
    if (!allocateBlit(&copy))
      return false;

    auto *upload = static_cast<uint8_t *>(allocateUpload(*copy, packed.bytes));
    if (!retainAllocation(allocation))
      return false;
    for (size_t image = 0; image < packed.size.depth; image++) {
      auto *dst = upload + image * packed.bytes_per_image;
      auto *src = static_cast<const uint8_t *>(data) + image * src_image;
      if (format_flags & MTL_DXGI_FORMAT_EMULATED_RGB32) {
        for (size_t row = 0; row < packed.rows; row++)
          CopyRGB32(dst + row * packed.bytes_per_row, src + row * src_row, packed.size.width, true);
      } else {
        CopyTextureRows(dst, packed.bytes_per_row, src, src_row, packed.bytes_per_row, packed.rows);
      }
    }
    CopyToLevel(
        *copy, allocation, slice, level, packed.size, packed.bytes_per_row, is_3d ? packed.bytes_per_image : 0
    );
    tx.commit();
    return true;
  });

  if (seq && allocation->signedBC) {
    bool is_bc7 = texture->pixelFormat() == WMTPixelFormatBC7_RGBAUnorm ||
                  texture->pixelFormat() == WMTPixelFormatBC7_RGBAUnorm_sRGB;
    auto src_bytes = static_cast<const uint8_t *>(data);
    std::vector<uint8_t> normalized;
    std::vector<float> decoded;
    uint32_t channels = texture->pixelFormat() == WMTPixelFormatBC5_RGUnorm ||
                        texture->pixelFormat() == WMTPixelFormatBC5_RGSnorm ? 2 : 1;
    size_t decoded_row = size_t(packed.size.width) * channels * sizeof(float);
    size_t decoded_image = decoded_row * packed.size.height;
    if (is_bc7) {
      normalized.assign(packed.bytes, 0);
      uint32_t bw = align(packed.size.width, 4u) / 4u, bh = align(packed.size.height, 4u) / 4u;
      for (uint32_t z = 0; z < packed.size.depth; z++)
        for (uint32_t y = 0; y < bh; y++)
          for (uint32_t x = 0; x < bw; x++) {
            auto *dst_block = normalized.data() + z * packed.bytes_per_image + y * packed.bytes_per_row + x * 16;
            const auto *src_block = src_bytes + z * src_image + y * src_row + x * 16;
            if (src_block[0] == 0)
              dst_block[0] = 0x40;
            else
              memcpy(dst_block, src_block, 16);
          }
    } else {
      decoded.resize(size_t(packed.size.width) * packed.size.height * channels * packed.size.depth);
      for (uint32_t z = 0; z < packed.size.depth; z++)
        for (uint32_t y = 0; y < packed.size.height; y++)
          for (uint32_t x = 0; x < packed.size.width; x++)
            for (uint32_t channel = 0; channel < channels; channel++) {
              uint32_t words[2];
              memcpy(words,
                     src_bytes + z * src_image + size_t(y / 4) * src_row +
                         size_t(x / 4) * channels * 8 + channel * 8,
                     8);
              auto value = decodeBCSnorm(words[0], words[1], (y % 4) * 4 + x % 4);
              decoded[((size_t(z) * packed.size.height + y) * packed.size.width + x) * channels + channel] =
                  float(value.numerator) / value.denominator;
            }
    }
    seq = retryWithFlush([&] {
      CommandTransaction tx(*this);
      if (!retainAllocation(allocation))
        return false;
      wmtcmd_blit_copy_from_buffer_to_texture *bc_copy = nullptr;
      if (!allocateBlit(&bc_copy))
        return false;
      if (is_bc7) {
        memcpy(allocateUpload(*bc_copy, packed.bytes), normalized.data(), packed.bytes);
        bc_copy->type = WMTBlitCommandCopyFromBufferToTexture;
        bc_copy->bytes_per_row = packed.bytes_per_row;
        bc_copy->bytes_per_image = is_3d ? packed.bytes_per_image : 0;
      } else {
        memcpy(allocateUpload(*bc_copy, decoded_image * packed.size.depth), decoded.data(), decoded_image * packed.size.depth);
        bc_copy->type = WMTBlitCommandCopyFromBufferToTexture;
        bc_copy->bytes_per_row = decoded_row;
        bc_copy->bytes_per_image = is_3d ? decoded_image : 0;
      }
      bc_copy->size = {packed.size.width, packed.size.height, packed.size.depth};
      bc_copy->dst = allocation->signedBC;
      bc_copy->slice = slice;
      bc_copy->level = level;
      bc_copy->origin = {0, 0, 0};
      tx.commit();
      return true;
    });
  }

  return seq;
}

uint64_t
ResourceInitializer::initDepthStencilWithData(
    const Texture *texture, TextureAllocation *allocation, uint32_t slice, uint32_t level, const void *data,
    size_t row_pitch, bool is_d24s8
) {
  auto width_sub = std::max(1u, texture->width() >> level);
  auto height_sub = std::max(1u, texture->height() >> level);

  size_t depth_bytes_per_row = 4 * width_sub;
  size_t stencil_bytes_per_row = align(width_sub, 4u);

  size_t depth_bytes_per_image = depth_bytes_per_row * height_sub;
  size_t stencil_bytes_per_image = stencil_bytes_per_row * height_sub;

  return retryWithFlush([&] {
    CommandTransaction tx(*this);
    wmtcmd_blit_copy_from_buffer_to_texture *depth_copy = nullptr;
    if (!allocateBlit(&depth_copy))
      return false;
    wmtcmd_blit_copy_from_buffer_to_texture *stencil_copy = nullptr;
    if (!allocateBlit(&stencil_copy))
      return false;

    auto *depth_plane = static_cast<float *>(allocateUpload(*depth_copy, depth_bytes_per_image));
    auto *stencil_plane = static_cast<uint8_t *>(allocateUpload(*stencil_copy, stencil_bytes_per_image));
    if (!retainAllocation(allocation))
      return false;
    for (auto row = 0u; row < height_sub; row++) {
      auto src_data = static_cast<const uint8_t *>(ptr_add(data, row * row_pitch));
      float *depth_row = depth_plane + row * width_sub;
      uint8_t *stencil_row = stencil_plane + row * stencil_bytes_per_row;
      if (is_d24s8) {
        for (auto x = 0u; x < width_sub; x++) {
          uint32_t packed;
          memcpy(&packed, src_data + x * 4, 4);
          depth_row[x] = (float)(packed & 0xFFFFFF) / (float)(0xFFFFFF);
          stencil_row[x] = (uint8_t)(packed >> 24);
        }
      } else {
        for (auto x = 0u; x < width_sub; x++) {
          memcpy(depth_row + x, src_data + x * 8, 4);
          stencil_row[x] = src_data[x * 8 + 4];
        }
      }
    }
    const WMTSize size{width_sub, height_sub, 1};
    CopyToLevel(
        *depth_copy, allocation, slice, level, size, depth_bytes_per_row, 0, WMTBlitOptionDepthFromDepthStencil
    );
    CopyToLevel(
        *stencil_copy, allocation, slice, level, size, stencil_bytes_per_row, 0, WMTBlitOptionStencilFromDepthStencil
    );
    tx.commit();
    return true;
  });
}

std::uint64_t
ResourceInitializer::flushInternal() {
  auto pool = WMT::MakeAutoreleasePool();

  auto seq_id = current_seq_id_++;
  auto cmdbuf = upload_queue_.commandBuffer();
  encode(cmdbuf);
  cmdbuf.encodeSignalEvent(upload_queue_event_, seq_id);
  cmdbuf.commit();
  reset();
  cached_coherent_seq_id = upload_queue_event_.signaledValue();
  uploads_.free_blocks(cached_coherent_seq_id);
  return seq_id;
}

uint64_t
ResourceInitializer::flushToWait() {
  std::lock_guard<mullion::mutex> lock(mutex_);

  if (idle()) {
    uploads_.free_blocks(cached_coherent_seq_id);
    if (cached_coherent_seq_id == current_seq_id_ - 1)
      return 0;
    cached_coherent_seq_id = upload_queue_event_.signaledValue();
    if (cached_coherent_seq_id == current_seq_id_ - 1)
      return 0;
    return current_seq_id_ - 1;
  }

  return flushInternal();
}

void
ResourceInitializer::reset() {
  cpu_command_heap_offset = 0;

  clear_render_pass_head.next = nullptr;
  clear_render_pass_tail = &clear_render_pass_head;

  blit_cmd_head.type = WMTBlitCommandNop;
  blit_cmd_head.next.set(nullptr);
  blit_cmd_tail = (wmtcmd_base *)&blit_cmd_head;

  ref_tracker.clear();
}

void
ResourceInitializer::encode(WMT::CommandBuffer cmdbuf) {

  auto clear_pass = clear_render_pass_head.next;
  while (clear_pass) {
    auto r = cmdbuf.renderCommandEncoder(clear_pass->info);
    r.endEncoding();
    clear_pass = clear_pass->next;
  }

  if (blit_cmd_head.next.ptr) {
    auto b = cmdbuf.blitCommandEncoder();
    b.encodeCommands(&blit_cmd_head);
    b.endEncoding();
  }
}

void *
ResourceInitializer::allocateUpload(wmtcmd_blit_copy_from_buffer_to_texture &copy, size_t size) {
  auto [block, offset] =
      uploads_.allocate(current_seq_id_, cached_coherent_seq_id, size, kResourceInitializerGpuUploadHeapAlignment);
  auto slice = block.slice(offset);
  copy.src = slice.buffer;
  copy.src_offset = slice.offset;
  return slice.mapped;
}

bool
ResourceInitializer::retainAllocation(Allocation *allocation) {
  constexpr size_t block_size = 0x20;
  while (unlikely(!ref_tracker.track(allocation))) {
    auto temp = allocateCpuHeap<intptr_t[block_size]>();
    if (!temp)
      return false;
    ref_tracker.addStorage(temp, block_size * sizeof(intptr_t));
  }
  return true;
}

WMT::Buffer
ResourceInitializer::allocateZeroBuffer(size_t size) {
  if (zero_buffer_size_ < size) {
    // queued copies hold the old buffer's handle until the blits have been submitted
    if (zero_buffer_ && blit_cmd_head.next.ptr)
      return {};

    CommandTransaction tx(*this);
    wmtcmd_blit_fillbuffer *fill = nullptr;
    if (!allocateBlit(&fill)) {
      return {};
    }

    WMTBufferInfo buffer_info;
    buffer_info.gpu_address = 0;
    buffer_info.length = size;
    buffer_info.memory.set(nullptr);
    buffer_info.options = WMTResourceStorageModePrivate | WMTResourceHazardTrackingModeUntracked;
    auto buffer = device_.newBuffer(buffer_info);
    if (!buffer)
      throw std::bad_alloc();
    zero_buffer_ = std::move(buffer);
    zero_buffer_size_ = size;

    fill->type = WMTBlitCommandFillBuffer;
    fill->buffer = zero_buffer_;
    fill->length = size;
    fill->offset = 0;
    fill->value = 0;
    tx.commit();
  }
  return zero_buffer_;
}

} // namespace mullion