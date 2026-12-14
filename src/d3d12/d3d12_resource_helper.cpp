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

#include "d3d12_device.hpp"
#include <bit>

namespace mullion {

template <typename VIEW_DESC> struct ViewDimensions;
template <> struct ViewDimensions<D3D12_DEPTH_STENCIL_VIEW_DESC> {
  static constexpr auto line = D3D12_DSV_DIMENSION_TEXTURE1D, lines = D3D12_DSV_DIMENSION_TEXTURE1DARRAY,
                        plane = D3D12_DSV_DIMENSION_TEXTURE2D, planes = D3D12_DSV_DIMENSION_TEXTURE2DARRAY,
                        multisample = D3D12_DSV_DIMENSION_TEXTURE2DMS,
                        multisamples = D3D12_DSV_DIMENSION_TEXTURE2DMSARRAY;
  static constexpr const char *name = "DSV";
};
template <> struct ViewDimensions<D3D12_RENDER_TARGET_VIEW_DESC> {
  static constexpr auto line = D3D12_RTV_DIMENSION_TEXTURE1D, lines = D3D12_RTV_DIMENSION_TEXTURE1DARRAY,
                        plane = D3D12_RTV_DIMENSION_TEXTURE2D, planes = D3D12_RTV_DIMENSION_TEXTURE2DARRAY,
                        multisample = D3D12_RTV_DIMENSION_TEXTURE2DMS,
                        multisamples = D3D12_RTV_DIMENSION_TEXTURE2DMSARRAY, volume = D3D12_RTV_DIMENSION_TEXTURE3D;
  static constexpr const char *name = "RTV";
};
template <> struct ViewDimensions<D3D12_SHADER_RESOURCE_VIEW_DESC> {
  static constexpr auto line = D3D12_SRV_DIMENSION_TEXTURE1D, lines = D3D12_SRV_DIMENSION_TEXTURE1DARRAY,
                        plane = D3D12_SRV_DIMENSION_TEXTURE2D, planes = D3D12_SRV_DIMENSION_TEXTURE2DARRAY,
                        multisample = D3D12_SRV_DIMENSION_TEXTURE2DMS,
                        multisamples = D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY, volume = D3D12_SRV_DIMENSION_TEXTURE3D;
  static constexpr const char *name = "SRV";
};
template <> struct ViewDimensions<D3D12_UNORDERED_ACCESS_VIEW_DESC> {
  static constexpr auto line = D3D12_UAV_DIMENSION_TEXTURE1D, lines = D3D12_UAV_DIMENSION_TEXTURE1DARRAY,
                        plane = D3D12_UAV_DIMENSION_TEXTURE2D, planes = D3D12_UAV_DIMENSION_TEXTURE2DARRAY,
                        multisample = UAV_DIMENSION_TEXTURE2DMS, multisamples = UAV_DIMENSION_TEXTURE2DMSARRAY,
                        volume = D3D12_UAV_DIMENSION_TEXTURE3D;
  static constexpr const char *name = "UAV";
};

template <typename VIEW_DESC>
HRESULT
ExtractEntireResourceViewDescription(const D3D12_RESOURCE_DESC &ResourceDesc, VIEW_DESC &viewDescOut) {
  using D = ViewDimensions<VIEW_DESC>;
  constexpr bool is_srv = std::is_same_v<VIEW_DESC, D3D12_SHADER_RESOURCE_VIEW_DESC>;
  constexpr bool is_dsv = std::is_same_v<VIEW_DESC, D3D12_DEPTH_STENCIL_VIEW_DESC>;
  constexpr bool is_uav = std::is_same_v<VIEW_DESC, D3D12_UNORDERED_ACCESS_VIEW_DESC>;

  viewDescOut = {};
  viewDescOut.Format = ResourceDesc.Format;
  if constexpr (is_srv)
    viewDescOut.Shader4ComponentMapping = kDefaultShader4Component;

  auto set_mips = [&](auto &view) {
    if constexpr (is_srv)
      view.MipLevels = ResourceDesc.MipLevels;
  };

  switch (ResourceDesc.Dimension) {
  case D3D12_RESOURCE_DIMENSION_BUFFER:
    ERR("Unsupported buffer ", D::name);
    return E_FAIL;
  case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
    if (ResourceDesc.DepthOrArraySize > 1) {
      viewDescOut.ViewDimension = D::lines;
      viewDescOut.Texture1DArray.ArraySize = ResourceDesc.DepthOrArraySize;
      set_mips(viewDescOut.Texture1DArray);
    } else {
      viewDescOut.ViewDimension = D::line;
      set_mips(viewDescOut.Texture1D);
    }
    return S_OK;
  case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
    if (ResourceDesc.SampleDesc.Count > 1) {
      viewDescOut.ViewDimension = ResourceDesc.DepthOrArraySize > 1 ? D::multisamples : D::multisample;
      if constexpr (is_uav) {
        reinterpret_cast<TEX2DMS_ARRAY_UAV &>(viewDescOut.Texture2D) = {
            .FirstArraySlice = 0, .ArraySize = ResourceDesc.DepthOrArraySize
        };
      } else if (ResourceDesc.DepthOrArraySize > 1) {
        viewDescOut.Texture2DMSArray.ArraySize = ResourceDesc.DepthOrArraySize;
      }
    } else if (ResourceDesc.DepthOrArraySize > 1) {
      viewDescOut.ViewDimension = D::planes;
      viewDescOut.Texture2DArray.ArraySize = ResourceDesc.DepthOrArraySize;
      set_mips(viewDescOut.Texture2DArray);
    } else {
      viewDescOut.ViewDimension = D::plane;
      set_mips(viewDescOut.Texture2D);
    }
    return S_OK;
  case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
    if constexpr (is_dsv) {
      ERR("Unsupported 3d DSV");
      return E_FAIL;
    } else {
      viewDescOut.ViewDimension = D::volume;
      if constexpr (is_srv)
        viewDescOut.Texture3D.MipLevels = ResourceDesc.MipLevels;
      else
        viewDescOut.Texture3D.WSize = ResourceDesc.DepthOrArraySize;
      return S_OK;
    }
  default:
    return FAIL(E_INVALIDARG);
  }
}

template HRESULT ExtractEntireResourceViewDescription<D3D12_DEPTH_STENCIL_VIEW_DESC>(
    const D3D12_RESOURCE_DESC &, D3D12_DEPTH_STENCIL_VIEW_DESC &
);
template HRESULT ExtractEntireResourceViewDescription<D3D12_RENDER_TARGET_VIEW_DESC>(
    const D3D12_RESOURCE_DESC &, D3D12_RENDER_TARGET_VIEW_DESC &
);
template HRESULT ExtractEntireResourceViewDescription<D3D12_SHADER_RESOURCE_VIEW_DESC>(
    const D3D12_RESOURCE_DESC &, D3D12_SHADER_RESOURCE_VIEW_DESC &
);
template HRESULT ExtractEntireResourceViewDescription<D3D12_UNORDERED_ACCESS_VIEW_DESC>(
    const D3D12_RESOURCE_DESC &, D3D12_UNORDERED_ACCESS_VIEW_DESC &
);

constexpr D3D12_RESOURCE_STATES kExclusiveWrite =
    D3D12_RESOURCE_STATE_RENDER_TARGET | D3D12_RESOURCE_STATE_UNORDERED_ACCESS | D3D12_RESOURCE_STATE_DEPTH_WRITE |
    D3D12_RESOURCE_STATE_STREAM_OUT | D3D12_RESOURCE_STATE_COPY_DEST | D3D12_RESOURCE_STATE_RESOLVE_DEST |
    D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_RESOURCE_STATE_VIDEO_DECODE_WRITE |
    D3D12_RESOURCE_STATE_VIDEO_PROCESS_WRITE | D3D12_RESOURCE_STATE_VIDEO_ENCODE_WRITE;

HRESULT
ValidateResourceStates(
    D3D12_RESOURCE_STATES State, const D3D12_HEAP_PROPERTIES &HeapProps, const D3D12_RESOURCE_DESC &Desc
) {
  if (State & kExclusiveWrite) {
    if (State & ~kExclusiveWrite)
      return FAIL(E_INVALIDARG);
    if (!std::has_single_bit(uint32_t(State)))
      return FAIL(E_INVALIDARG);
  }

  if (State == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE &&
      (Desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
       !(Desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)))
    return FAIL(E_INVALIDARG);

  switch (uint32_t(HeapProps.Type)) {
  case D3D12_HEAP_TYPE_UPLOAD: {
    if (State & ~D3D12_RESOURCE_STATE_GENERIC_READ)
      return FAIL(E_INVALIDARG);
    break;
  }
  case D3D12_HEAP_TYPE_READBACK: {
    if (State != D3D12_RESOURCE_STATE_COPY_DEST && State != D3D12_RESOURCE_STATE_COMMON)
      return FAIL(E_INVALIDARG);
    break;
  }
  default:
    break;
  }

  return S_OK;
}

bool
IsCpuVisibleHeap(const D3D12_HEAP_PROPERTIES &HeapProps) {
  switch (uint32_t(HeapProps.Type)) {
  case D3D12_HEAP_TYPE_UPLOAD:
  case D3D12_HEAP_TYPE_READBACK:
  case sdk::D3D12_HEAP_TYPE_GPU_UPLOAD:
    return true;
  case D3D12_HEAP_TYPE_CUSTOM:
    return HeapProps.CPUPageProperty != D3D12_CPU_PAGE_PROPERTY_NOT_AVAILABLE;
  default:
    return false;
  }
}

HRESULT
MTLD3D12Device::ValidateResourceDescs(
    const D3D12_RESOURCE_DESC *pDesc, const D3D12_HEAP_PROPERTIES *pHeapProps, const D3D12_CLEAR_VALUE *clear
) const {
  if (!pDesc || !pHeapProps)
    return FAIL(E_INVALIDARG);
  auto HeapType = pHeapProps->Type;
  switch (uint32_t(HeapType)) {
  case D3D12_HEAP_TYPE_UPLOAD: {
    if (pDesc->Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)
      return FAIL(E_INVALIDARG);
    if (pDesc->Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)
      return FAIL(E_INVALIDARG);
    if (pDesc->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER)
      return FAIL(E_INVALIDARG);
    break;
  }
  case D3D12_HEAP_TYPE_READBACK: {
    if (pDesc->Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)
      return FAIL(E_INVALIDARG);
    if (pDesc->Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)
      return FAIL(E_INVALIDARG);
    if (pDesc->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER)
      return FAIL(E_INVALIDARG);
    break;
  }
  case D3D12_HEAP_TYPE_DEFAULT:
  case D3D12_HEAP_TYPE_CUSTOM:
  case sdk::D3D12_HEAP_TYPE_GPU_UPLOAD:
    break;
  default:
    return FAIL(E_INVALIDARG);
  }

  switch (pDesc->Dimension) {
  case D3D12_RESOURCE_DIMENSION_BUFFER: {
    if (pDesc->Flags & (D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS))
      return FAIL(E_INVALIDARG);
    if (pDesc->Layout != D3D12_TEXTURE_LAYOUT_ROW_MAJOR)
      return FAIL(E_INVALIDARG);
    // Microsoft Learn, D3D12_RESOURCE_DESC, Buffers.
    if (clear || !pDesc->Width || pDesc->Width > max_buffer_length ||
        (pDesc->Alignment && pDesc->Alignment != D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT) ||
        pDesc->Height != 1 || pDesc->DepthOrArraySize != 1 || pDesc->MipLevels != 1 ||
        pDesc->Format != DXGI_FORMAT_UNKNOWN || pDesc->SampleDesc.Count != 1 || pDesc->SampleDesc.Quality)
      return FAIL(E_INVALIDARG);
    break;
  }
  case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
  case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
  case D3D12_RESOURCE_DIMENSION_TEXTURE3D: {
    if (pDesc->Layout != D3D12_TEXTURE_LAYOUT_ROW_MAJOR)
      break;
    if (pDesc->Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
      if (!(pDesc->Flags & D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER))
        return FAIL(E_INVALIDARG);
      if (pDesc->MipLevels != 1 || pDesc->DepthOrArraySize != 1)
        return FAIL(E_INVALIDARG);
      if (IsCpuVisibleHeap(*pHeapProps))
        return FAIL(E_INVALIDARG);
    } else {
      return FAIL(E_INVALIDARG);
    }
    break;
  }
  default:
    break;
  }

  return S_OK;
}

HRESULT
ValidateHeapProperties(const D3D12_HEAP_PROPERTIES &HeapProps, D3D12_HEAP_FLAGS Flags) {
  switch (uint32_t(HeapProps.Type)) {
  case D3D12_HEAP_TYPE_DEFAULT:
  case D3D12_HEAP_TYPE_READBACK: {
    if (Flags & D3D12_HEAP_FLAG_ALLOW_WRITE_WATCH)
      return FAIL(E_INVALIDARG);
    [[fallthrough]];
  }
  case D3D12_HEAP_TYPE_UPLOAD:
  case sdk::D3D12_HEAP_TYPE_GPU_UPLOAD: {
    if (HeapProps.CPUPageProperty != D3D12_CPU_PAGE_PROPERTY_UNKNOWN)
      return FAIL(E_INVALIDARG);
    if (HeapProps.MemoryPoolPreference != D3D12_MEMORY_POOL_UNKNOWN)
      return FAIL(E_INVALIDARG);
    break;
  }
  case D3D12_HEAP_TYPE_CUSTOM: {
    if (HeapProps.CPUPageProperty == D3D12_CPU_PAGE_PROPERTY_UNKNOWN)
      return FAIL(E_INVALIDARG);
    if (HeapProps.MemoryPoolPreference == D3D12_MEMORY_POOL_UNKNOWN)
      return FAIL(E_INVALIDARG);
    break;
  }
  default:
    return FAIL(E_INVALIDARG);
  }

  // a UMA adapter has no pool L1
  if (HeapProps.MemoryPoolPreference == D3D12_MEMORY_POOL_L1)
    return FAIL(E_INVALIDARG);
  bool gpu_upload = HeapProps.Type == sdk::D3D12_HEAP_TYPE_GPU_UPLOAD;

  if ((Flags & D3D12_HEAP_FLAG_SHARED_CROSS_ADAPTER) && IsCpuVisibleHeap(HeapProps))
    return FAIL(E_INVALIDARG);
  // D3D12 GPU Upload Heaps, Restrictions
  if (gpu_upload && (Flags & (D3D12_HEAP_FLAG_SHARED | D3D12_HEAP_FLAG_ALLOW_DISPLAY)))
    return FAIL(E_INVALIDARG);

  // TODO(d3d12): check NodeMask
  return S_OK;
}

D3D12_BOX
GetResourceExtent(const D3D12_RESOURCE_DESC &Desc, UINT MipSlice) {
  D3D12_BOX box{.left=0, .top=0, .front=0, .right=1, .bottom=1, .back=1};
  switch (Desc.Dimension) {
  default:
    break;
  case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
    box.back = std::max<uint32_t>(1u, Desc.DepthOrArraySize >> MipSlice);
    [[fallthrough]];
  case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
    box.bottom = std::max<uint32_t>(1u, Desc.Height >> MipSlice);
    [[fallthrough]];
  case D3D12_RESOURCE_DIMENSION_BUFFER:
  case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
    box.right = std::max<uint32_t>(1u, Desc.Width >> MipSlice);
    break;
  }
  return box;
}

UINT
DecomposeSubresource(
    const D3D12_RESOURCE_DESC &Desc, UINT Subresource, UINT *pMipSlice, UINT *pArraySlice, UINT *pPlaneSlice
) {
  uint32_t ExtentOr = Desc.Width;
  uint32_t ArraySize = 1;
  switch (Desc.Dimension) {
  default:
    return 1;
  case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
    ArraySize = Desc.DepthOrArraySize;
    break;
  case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
    ExtentOr |= Desc.Height;
    ArraySize = Desc.DepthOrArraySize;
    break;
  case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
    ExtentOr |= Desc.Height | Desc.DepthOrArraySize;
    break;
  }
  auto MaxMipLevels = uint32_t(std::bit_width(uint32_t(ExtentOr)));
  auto MipLevels = Desc.MipLevels ? Desc.MipLevels : MaxMipLevels;

  if (pMipSlice)
    *pMipSlice = Subresource % MipLevels;
  if (pArraySlice)
    *pArraySlice = ((Subresource / MipLevels) % ArraySize);
  if (pPlaneSlice)
    *pPlaneSlice = (Subresource / (MipLevels * ArraySize));
  return MipLevels;
}

bool
IsD3D12BoxInBounds(const D3D12_BOX &box, const D3D12_BOX &bounds) {
  if (box.left < bounds.left)
    return false;
  if (box.top < bounds.top)
    return false;
  if (box.front < bounds.front)
    return false;
  if (box.right > bounds.right)
    return false;
  if (box.bottom > bounds.bottom)
    return false;
  if (box.back > bounds.back)
    return false;

  return true;
}

} // namespace mullion