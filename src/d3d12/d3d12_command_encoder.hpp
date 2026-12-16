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

#pragma once

#include "mullion_texture.hpp"
#include "mullion_scaler.hpp"
#include "mullion_command_constants.hpp"
#include <algorithm>
#include <cstdint>
#include <type_traits>
#include <optional>
#include <span>
#include <type_traits>
#include <variant>
#include "mullion_context.hpp"

namespace mullion {

// a run of PipelineStatisticsResult in one GPU heap buffer: `used` of `capacity` are the pass's draws'. A pass starts
// with a small block and each next one doubles up to kCapacity, so a pass of a few draws does not take 56 KB of the
// recording arena (a list of hundreds of passes would not fit)
struct StatisticsBlock {
  static constexpr uint32_t kFirstCapacity = 16;
  static constexpr uint32_t kCapacity = 1024;
  obj_handle_t buffer;
  uint64_t offset, address;
  uint32_t used, capacity;
  StatisticsBlock *next;
};

// bindings recorded once; the queue submits each part before making the next
struct ComputePartsEncoderData : ComputeEncoderData {
  std::variant<WMTSize, const D3D12_DISPATCH_ARGUMENTS *> dispatch;
  uint64_t at_once;

  bool is_indirect() const {
    return std::holds_alternative<const D3D12_DISPATCH_ARGUMENTS *>(dispatch);
  }
  WMTSize extent() const {
    return std::visit(
        [](const auto &d) -> WMTSize {
          if constexpr (std::is_same_v<std::decay_t<decltype(d)>, WMTSize>)
            return d;
          else
            return {.width = d->ThreadGroupCountX, .height = d->ThreadGroupCountY, .depth = d->ThreadGroupCountZ};
        },
        dispatch
    );
  }
};
static_assert(std::is_trivially_destructible_v<ComputePartsEncoderData>);
struct AccelerationStructure;
struct AccelerationStructureInputs;

// a build or a copy fills a structure when the queue gets to it: its inputs are then `kept`, or those `from` has
struct AccelerationStructureFilled {
  using Source = std::variant<std::monostate, AccelerationStructureInputs *, AccelerationStructure *>;
  AccelerationStructure *structure;
  Source source;
  AccelerationStructureFilled *next;
};
static_assert(std::is_trivially_destructible_v<AccelerationStructureFilled>);
struct AccelerationStructureEncoderData : EncoderData {
  wmtcmd_accelerationstructure_nop cmd_head;
  wmtcmd_base *cmd_tail;
  // in the order of the pass's commands
  AccelerationStructureFilled *filled, **filled_tail;
};

// the passes up to `end` are left out when the predication region's kernel wrote that it skips
struct PredicateEncoderData : EncoderData {
  uint32_t skips_offset = 0;
  EncoderData *end = nullptr;
};

// MetalFX temporal upscaling (`Temporal`), spatial upscaling (`Spatial`, a frame's upscale while its temporal
// scaler is being made ready), temporal denoised upscaling (`Denoised`), or frame interpolation (`Interpolate`).
struct UpscaleEncoderData : EncoderData {
  struct Temporal {
    Rc<TemporalScaler> scaler;
    WMT::Texture color, output, depth, motion, exposure, reactive;
    WMT::Reference<WMT::Texture> converted_depth, converted_motion;
    WMTFXTemporalScalerProps props;
  };
  struct Spatial {
    Rc<SpatialScaler> scaler;
    WMT::Texture color, output;
  };
  struct Denoised {
    Rc<DenoisedScaler> scaler;
    WMTFXDenoisedScaleArgs args;
  };
  struct Interpolate {
    Rc<FrameInterpolator> interpolator;
    WMTFXFrameInterpolateArgs args;
  };
  std::variant<Temporal, Spatial, Denoised, Interpolate> op;
};

// a command on acceleration structures that cannot be recorded when the application records it: a deserializing
// copy, whose source is in memory only once the work before has run, or a command on a structure that such a copy
// makes. the queue records it when it gets there, on a list of its own
struct LaterEncoderData : EncoderData {
  struct Copy {
    D3D12_GPU_VIRTUAL_ADDRESS destination, source;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE mode;
  };
  struct Information {
    const D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC *desc;
    std::span<const D3D12_GPU_VIRTUAL_ADDRESS> sources;
  };
  struct Build {
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC desc;
    std::span<const D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC> information;
  };
  std::variant<Copy, Information, Build> command;

  explicit LaterEncoderData(std::variant<Copy, Information, Build> cmd) : command(cmd) {}
};
static_assert(std::is_trivially_destructible_v<LaterEncoderData>);

// timestamp queries' samples, copied to a buffer: Metal makes them readable only once their command buffer completes.
// a readback heap's buffer is one the GPU never reads, so the CPU writes it then, through `readback` at its memory
struct ResolveTimestampsData : EncoderData {
  MTLD3D12QueryHeap &heap;
  ID3D12Resource *readback = nullptr;
  void *memory = nullptr;
  uint32_t start = 0;
  uint32_t count = 0;
  WMT::Buffer dst;
  uint64_t dst_offset = 0;

  explicit ResolveTimestampsData(MTLD3D12QueryHeap &heap) : heap(heap) {}
};

}; // namespace mullion
