/*
 * Copyright 2026 Feifan He for CodeWeavers
 * Copyright 2026 Marc-Aurel Zent for CodeWeavers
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

#include "mullion_command_queue.hpp"
#include "util_cpu_fence.hpp"
#include "mullion_heartbeat.hpp"
#include "mullion_memory.hpp"
#include "Metal.hpp"
#include "mullion_statistics.hpp"
#include "util_env.hpp"
#include "util_win32_compat.h"
#include <atomic>
#include "mullion_qos.hpp"

namespace mullion {

WMTSampleBufferAttachmentInfo
CommandQueue::ProfilePass(EncoderData *pass, diag::ProfileBuffer *&profiled) {
  auto &buffer = profile_->buffers[argument_encoding_ctx.currentSeqId() % kCommandChunkCount];
  buffer.presents += pass->type == EncoderType::Present;
  buffer.timestamps += pass->type == EncoderType::SampleTimestamp;
  const char *kind = pass->type == EncoderType::Render            ? "Render"
                     : pass->type == EncoderType::Compute         ? "Compute"
                     : pass->type == EncoderType::Blit            ? "Blit"
                     : pass->type == EncoderType::Clear           ? "Clear"
                     : pass->type == EncoderType::Resolve         ? "Resolve"
                     : pass->type == EncoderType::SpatialUpscale  ? "SpatialUpscale"
                     : pass->type == EncoderType::TemporalUpscale ? "TemporalUpscale"
                                                                  : nullptr;
  if (!kind)
    return {};
  auto seq = pass->id;
  std::string runs, targets;
  auto target = [&](const char *binding, unsigned slot, WMT::Texture texture, unsigned level, unsigned slice) {
    if (texture)
      targets +=
          diag::Line("target", profile_->id, argument_encoding_ctx.currentSeqId(), seq, binding, slot, texture.handle,
                     texture.width(), texture.height(), uint64_t(texture.pixelFormat()), level, slice);
  };
  auto run = [&](uint64_t pipeline) {
    if (!runs.empty())
      runs += '|';
    runs += str::format("Render:", pipeline, "*1*1*0");
  };
  if (pass->type == EncoderType::Render) {
    auto data = static_cast<RenderEncoderData *>(pass);
    for (unsigned i = 0; i < data->colors.size(); i++) {
      auto &color = data->colors[i];
      target("color", i, color.attachment.texture(), color.level, color.slice);
      target("resolve", i, color.resolve_attachment.texture(), color.resolve_level, color.resolve_slice);
    }
    target("depth", 0, data->depth.attachment.texture(), data->depth.level, data->depth.slice);
    target("stencil", 0, data->stencil.attachment.texture(), data->stencil.level, data->stencil.slice);
    auto &commands = argument_encoding_ctx.emulated_cmd;
    if (!data->draw_auto_marshals.empty())
      run(commands.draw_auto_arguments_marshal);
    if (!data->mesh_dispatch_marshals.empty())
      run(commands.mesh_dispatch_marshal);
    auto drawn = diag::PipelineRuns(data->cmd_head, [](uint64_t pipeline) {
      return str::format("Render:", pipeline);
    });
    if (!runs.empty() && !drawn.empty())
      runs += '|';
    runs += drawn;
  } else if (pass->type == EncoderType::Compute) {
    runs = diag::PipelineRuns(static_cast<ComputeEncoderData *>(pass)->cmd_head, [](uint64_t pipeline) {
      return str::format("Compute:", pipeline);
    });
  } else if (pass->type == EncoderType::Clear) {
    auto data = static_cast<ClearEncoderData *>(pass);
    target(data->clear_dsv ? "depth-stencil" : "color", 0, data->attachment.texture(), 0, 0);
  } else if (pass->type == EncoderType::Resolve) {
    auto data = static_cast<ResolveEncoderData *>(pass);
    target("color", 0, data->src.texture(), 0, 0);
    target("resolve", 0, data->dst.texture(), 0, 0);
  } else if (pass->type == EncoderType::SpatialUpscale) {
    auto data = static_cast<SpatialUpscaleData *>(pass);
    target("input", 0, data->backbuffer, 0, 0);
    target("output", 0, data->upscaled, 0, 0);
  } else if (pass->type == EncoderType::TemporalUpscale) {
    auto data = static_cast<TemporalUpscaleData *>(pass);
    target("input", 0, data->input, 0, 0);
    target("output", 0, data->output, 0, 0);
    target("depth", 0, data->depth, 0, 0);
    target("motion", 0, data->motion_vector, 0, 0);
    target("exposure", 0, data->exposure, 0, 0);
  }
  const uint32_t count = pass->type == EncoderType::Render ? WMTRenderTimestampSamples : WMTTimestampSamplesPerStage;
  // a fresh page only helps if the pass fits an empty one. a failed take leaves an empty
  // page for the rest of this submission, even when the first capacity probe failed.
  if (buffer.samples.empty() ||
      (count <= timestamp_samples.limit && count > timestamp_samples.limit - buffer.samples.back().used))
    buffer.samples.push_back({timestamp_samples.Take(device, false, usesMetal4())});
  // a failed rollover for a render pass can leave room for a shorter pass on the preceding page
  auto page = buffer.samples.size() - 1;
  if (page && !buffer.samples.back().buffer)
    --page;
  auto &samples = buffer.samples[page];
  uint32_t first = ~0u;
  WMTSampleBufferAttachmentInfo attachment{};
  if (samples.buffer && count <= timestamp_samples.limit - samples.used) {
    first = samples.used;
    samples.used += count;
    attachment = {samples.buffer, first, first + count - 1};
  }
  buffer.passes.push_back(
      {seq, diag::Now(), kind, std::move(runs), std::move(targets), uint32_t(page), first, count,
       pass->event_path ? pass->event_path : ""});
  profiled = &buffer;
  return attachment;
}

} // namespace mullion
