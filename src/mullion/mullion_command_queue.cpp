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
#include "Metal.hpp"
#include "mullion_heartbeat.hpp"
#include "util_env.hpp"
#include "util_win32_compat.h"
#include <algorithm>
#include <atomic>
#include "mullion_qos.hpp"
#include <utility>

namespace mullion {

void *
CommandChunk::allocate_cpu_heap(size_t size, size_t alignment) {
  return queue->AllocateCommandData(size, alignment);
}

CommandQueue::CommandQueue(WMT::Device device) :
    device(device),
    commandQueue(device.newCommandQueue(kCommandChunkCount)),
    event(device.newSharedEvent()),
    shared_event_listener(SharedEventListener_create()),
    cmd_library(device),
    counter_pool(device),
    initializer(device),
    allocators_(device),
    profiler_(device, timestamp_samples),
    argument_encoding_ctx(*this, device, cmd_library) {
  for (auto &chunk : chunks) {
    chunk.queue = this;
    chunk.reset();
  }
  event_listener_thread = mullion::thread([this]() { SharedEventListener_start(shared_event_listener); });
  encodeThread = mullion::thread([this]() { EncodingThread(); });
  finishThread = mullion::thread([this]() { WaitForFinishThread(); });
}

CommandQueue::~CommandQueue() {
  Shutdown();
}

void
CommandQueue::Drain() {
  drain_last_seq_ = CurrentSeqId() - 1;
  draining_.store(true, std::memory_order_release);
  ready_for_encode.advance();
  encodeThread.join();
}

void
CommandQueue::Shutdown() {
  if (stopped.load())
    return;
  // after Drain a cancelled wait and the chunks behind it have no completion callback.
  auto next = draining_.load() ? ready_for_commit.signaledValue() : CurrentSeqId();
  WaitCPUFence(next - 1);
  if (stopped.exchange(true))
    return;
  TRACE("Destructing command queue");
  ready_for_encode.advance();
  ready_for_commit.advance();
  SharedEventListener_destroy(shared_event_listener);
  if (encodeThread.joinable())
    encodeThread.join();
  if (finishThread.joinable())
    finishThread.join();
  if (event_listener_thread.joinable())
    event_listener_thread.join();
  for (auto &chunk : chunks)
    chunk.reset();
  argument_encoding_ctx.clearState();
}

void
CommandQueue::CommitCurrentChunk() {
  auto began = profiler_.Enabled() ? diag::Now() : 0;
  auto chunk_id = CurrentSeqId();
  auto &chunk = chunks[chunk_id % kCommandChunkCount];
  chunk.chunk_id = chunk_id;
  chunk.chunk_event_id = GetNextEventSeqId();
  chunk.frame_ = frame_pacer_.CurrentFrameId();
  chunk.resource_initializer_event_id = initializer.flushToWait();
  auto &statistics = CurrentFrameStatistics();
  statistics.command_buffer_count++;
  profiler_.RecordSubmit(chunk_id, began, chunk.signal_frame_latency_fence_ != ~0ull);
  ready_for_encode.advance();

  // the next recording can reuse a slot only after its previous chunk has been reset
  auto completed = cpu_coherent.signaledValue();
  if (chunk_id - completed >= kCommandChunkCount) {
    auto start = clock::now();
    cpu_coherent.wait(chunk_id + 1 - kCommandChunkCount);
    statistics.commit_interval += clock::now() - start;
    completed = cpu_coherent.signaledValue();
  }
  allocators_.FreeCommandData(completed);
  profiler_.RecordExecuteSpan(chunk_id, began);
}

void
CommandQueue::CommitChunkInternal(CommandChunk &chunk, uint64_t seq) {
  auto pool = WMT::MakeAutoreleasePool();

  capture_state.frame(device, chunk.frame_);

  auto cmdbuf = commandQueue.commandBuffer();
  chunk.attached_cmdbuf = cmdbuf;
  if (chunk.resource_initializer_event_id) {
    cmdbuf.encodeWaitForEvent(initializer.event(), chunk.resource_initializer_event_id);
  }
  auto began = profiler_.Enabled() ? diag::Now() : 0;
  chunk.encode(chunk.attached_cmdbuf, argument_encoding_ctx, encoding_cancelled_);
  if (encoding_cancelled_ || stopped.load(std::memory_order_acquire))
    return;
  profiler_.RecordEncodeAndCommit(seq, began);
  FLIGHT_HEAVY(
      Gpu, "context queue %p: chunk %llu of frame %llu commits as %#llx", this, seq, chunk.frame_, cmdbuf.handle
  );
  cmdbuf.commit();
  heartbeat::Submitted();

  ready_for_commit.advance();
}

uint32_t
CommandQueue::EncodingThread() {
  env::setThreadName("mullion-encode-thread");
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  qos::Render();
  uint64_t internal_seq = 1;
  while (!stopped.load()) {
    ready_for_encode.wait(internal_seq + 1);
    if (stopped.load() || (draining_.load(std::memory_order_acquire) && internal_seq > drain_last_seq_))
      break;
    auto &chunk = chunks[internal_seq % kCommandChunkCount];
    CommitChunkInternal(chunk, internal_seq);
    if (encoding_cancelled_)
      break;
    internal_seq++;
  }
  TRACE("encoder thread gracefully terminates");
  return 0;
}

uint32_t
CommandQueue::WaitForFinishThread() {
  env::setThreadName("mullion-finish-thread");
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
  qos::Render();
  uint64_t internal_seq = 1;
  while (!stopped.load()) {
    ready_for_commit.wait(internal_seq + 1);
    if (stopped.load())
      break;
    auto &chunk = chunks[internal_seq % kCommandChunkCount];
    if (profiler_.Enabled() || chunk.attached_cmdbuf.status() <= WMTCommandBufferStatusScheduled) {
      chunk.attached_cmdbuf.waitUntilCompleted();
    }
    auto completed = profiler_.Enabled() ? diag::Now() : 0;
    FLIGHT_HEAVY(
        Gpu, "context queue %p: chunk %llu completes, status %llu", this, internal_seq,
        uint64_t(chunk.attached_cmdbuf.status())
    );
    if (chunk.attached_cmdbuf.status() == WMTCommandBufferStatusError) {
      ERR("Device error at frame ", chunk.frame_, ": ", chunk.attached_cmdbuf.error().description().getUTF8String());
      // the first: Metal fails the command buffers after a fault too
      static bool dumped;
      if (!std::exchange(dumped, true))
        WMTFlightDump("a command buffer error");
    }
    if (auto logs = chunk.attached_cmdbuf.logs()) {
      for (auto &log : logs.elements()) {
        ERR("Frame ", chunk.frame_, ": ", log.description().getUTF8String());
      }
    }

    profiler_.ResolveCompletedChunk(internal_seq, chunk.attached_cmdbuf, completed, chunk.readback);

    uint64_t omitted = 0;
    for (auto word : chunk.readback.omitted)
      omitted = std::max(omitted, *word);
    if (omitted) {
      auto &bound = argument_encoding_ctx.indirect_geometry_bound;
      bound.store(std::max(bound.load(std::memory_order_relaxed), omitted), std::memory_order_relaxed);
      WARN(
          "Omitted indirect mesh draw (GS) because of too many object threadgroups (", omitted,
          "); later indirect draws reserve parts for this many"
      );
    }
    if (chunk.completed)
      chunk.completed();
    if (chunk.signal_frame_latency_fence_ != ~0ull)
      frame_pacer_.SignalFrameComplete(chunk.signal_frame_latency_fence_);

    chunk.reset();
    cpu_coherent.signal(internal_seq);

    allocators_.FreeGpuBlocks(internal_seq);

    internal_seq++;
  }
  TRACE("finishing thread gracefully terminates");
  return 0;
}

void
CommandQueue::Retain(uint64_t seq, Allocation *allocation) {
  auto &chunk = chunks[seq % kCommandChunkCount];
  auto &tracker = chunk.ref_tracker;
  while (unlikely(!tracker.track(allocation))) {
    auto [storage, block_size] = allocators_.AllocateRefTrackerStorage(seq, cpu_coherent.signaledValue());
    tracker.addStorage(storage, block_size);
  }
}

} // namespace mullion
