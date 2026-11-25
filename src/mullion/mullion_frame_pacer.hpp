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

#pragma once

#include "mullion_diag.hpp"
#include "util_cpu_fence.hpp"
#include <atomic>

namespace mullion {

class FramePacer {
protected:
  CpuFence frame_latency_fence_;
  uint64_t frame_count = 0;
  uint64_t awaited_until_frame_ = 0;
  // DXGI's default (IDXGIDevice1::SetMaximumFrameLatency)
  static constexpr uint32_t kDefaultLatency = 3;
  std::atomic_uint32_t max_latency_{kDefaultLatency};

public:
  uint64_t CurrentFrameSeq() {
    return frame_count + 1;
  }

  // the frame that has to be done before the Present of the one being recorded returns. taken under the recording lock,
  // as a later Present must not move this thread's wait.
  uint64_t PresentBoundary() const {
    const auto frame = frame_count + 1, limit = uint64_t(GetMaxLatency());
    return frame > limit ? frame - limit : 0;
  }

  void EndFrame() {
    ++frame_count;
  }

  bool FrameDone(uint64_t target) const {
    return frame_latency_fence_.signaledValue() >= target;
  }

  void WaitForFrame(uint64_t target) {
    if (FrameDone(target))
      return;
    auto began = diag::profile ? diag::Now() : 0;
    frame_latency_fence_.wait(target);
    if (began)
      diag::Waited("latency", began);
  }

  uint32_t GetMaxLatency() const { return max_latency_.load(std::memory_order_relaxed); }

  void SetMaxLatency(uint32_t value) {
    max_latency_.store(value ? value : kDefaultLatency, std::memory_order_relaxed);
  }

  // the application waited for results of the GPU. called, as Starved, by the thread that records
  void
  GPUAwaited() {
    awaited_until_frame_ = CurrentFrameSeq() + 1;
  }
};

} // namespace mullion
