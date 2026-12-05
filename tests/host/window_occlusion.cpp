// contract: WMTOcclusionState provides lock-free occlusion queries and monotonic timed waits
// that wake all waiting threads immediately when visibility returns or the host is released.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "unix/mullion_occlusion.h"

namespace {
using Clock = std::chrono::steady_clock;
int failures = 0;

void check(const char *name, bool cond) {
  if (!cond) {
    std::fprintf(stderr, "FAIL %s\n", name);
    failures++;
  }
}

int64_t ms_between(Clock::time_point a, Clock::time_point b) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
}
} // namespace

int main() {
  // 1. Initial state: not occluded, wait returns true immediately.
  {
    WMTOcclusionState s;
    WMTOcclusionStateInit(&s);
    auto t0 = Clock::now();
    check("initial_state", !WMTOcclusionStateIsOccluded(&s) && WMTOcclusionStateWaitUntilVisible(&s, 1000));
    check("initial_wait_immediate", ms_between(t0, Clock::now()) < 50);
    WMTOcclusionStateDestroy(&s);
  }

  // 2. Occluded timeout: 0ms returns false immediately; 50ms waits >= ~35ms.
  {
    WMTOcclusionState s;
    WMTOcclusionStateInit(&s);
    check("set_occluded", !WMTOcclusionStateSet(&s, true) && WMTOcclusionStateIsOccluded(&s));
    auto t0 = Clock::now();
    check("wait0_false", !WMTOcclusionStateWaitUntilVisible(&s, 0));
    check("wait0_immediate", ms_between(t0, Clock::now()) < 50);
    auto t1 = Clock::now();
    check("wait50_false", !WMTOcclusionStateWaitUntilVisible(&s, 50));
    check("wait50_elapsed", ms_between(t1, Clock::now()) >= 35);
    WMTOcclusionStateDestroy(&s);
  }

  // 3-4. Single-waiter instant wake and multi-waiter broadcast wake on unocclusion.
  for (int n : {1, 4}) {
    WMTOcclusionState s;
    WMTOcclusionStateInit(&s);
    WMTOcclusionStateSet(&s, true);
    std::atomic<int> ready{0};
    std::vector<uint8_t> res(n, 0);
    std::vector<Clock::time_point> done(n);
    std::vector<std::thread> waiters;
    for (int i = 0; i < n; ++i)
      waiters.emplace_back([&, i] {
        ready.fetch_add(1, std::memory_order_release);
        res[i] = WMTOcclusionStateWaitUntilVisible(&s, 2000) ? 1 : 0;
        done[i] = Clock::now();
      });
    while (ready.load(std::memory_order_acquire) < n) std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto wake = Clock::now();
    check(n == 1 ? "wake_prev_true" : "broadcast_prev_true", WMTOcclusionStateSet(&s, false));
    for (auto &t : waiters) t.join();
    for (int i = 0; i < n; ++i) {
      check(n == 1 ? "wake_true" : "broadcast_true", res[i] != 0);
      check(n == 1 ? "wake_prompt" : "broadcast_prompt", ms_between(wake, done[i]) < 300);
    }
    WMTOcclusionStateDestroy(&s);
  }

  // 5. Release wakes blocked waiters immediately while occluded; subsequent waits return immediately.
  {
    WMTOcclusionState s;
    WMTOcclusionStateInit(&s);
    WMTOcclusionStateSet(&s, true);
    std::atomic<bool> ready{false}, res{true};
    Clock::time_point done;
    std::thread waiter([&] {
      ready.store(true, std::memory_order_release);
      res.store(WMTOcclusionStateWaitUntilVisible(&s, 2000), std::memory_order_release);
      done = Clock::now();
    });
    while (!ready.load(std::memory_order_acquire)) std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    auto rel = Clock::now();
    check("release_flag_before", !WMTOcclusionStateIsReleased(&s));
    WMTOcclusionStateRelease(&s);
    check("release_flag_after", WMTOcclusionStateIsReleased(&s));
    waiter.join();
    check("release_wake_false", !res.load(std::memory_order_acquire));
    check("release_wake_prompt", ms_between(rel, done) < 300);
    auto t1 = Clock::now();
    check("release_subsequent_false", !WMTOcclusionStateWaitUntilVisible(&s, 2000));
    check("release_subsequent_immediate", ms_between(t1, Clock::now()) < 50);
    WMTOcclusionStateDestroy(&s);
  }

  // 6. Multi-threaded rapid toggle + wait stress (and idempotent Set transitions).
  {
    WMTOcclusionState s;
    WMTOcclusionStateInit(&s);
    check("idempotent_set", !WMTOcclusionStateSet(&s, false) && !WMTOcclusionStateSet(&s, true) &&
                                WMTOcclusionStateSet(&s, true) && WMTOcclusionStateSet(&s, false) &&
                                !WMTOcclusionStateSet(&s, false));
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> waits{0};
    std::vector<std::thread> waiters;
    for (int i = 0; i < 4; ++i)
      waiters.emplace_back([&] {
        while (!stop.load(std::memory_order_acquire)) {
          (void)WMTOcclusionStateIsOccluded(&s);
          (void)WMTOcclusionStateWaitUntilVisible(&s, 5);
          waits.fetch_add(1, std::memory_order_relaxed);
        }
      });
    std::thread flipper([&] {
      for (int i = 0; i < 200; ++i) {
        WMTOcclusionStateSet(&s, true);
        if ((i & 7) == 0) std::this_thread::sleep_for(std::chrono::microseconds(200));
        else std::this_thread::yield();
        WMTOcclusionStateSet(&s, false);
        std::this_thread::yield();
      }
      stop.store(true, std::memory_order_release);
      WMTOcclusionStateSet(&s, false);
    });
    flipper.join();
    for (auto &t : waiters) t.join();
    check("stress_waits", waits.load(std::memory_order_relaxed) > 0 && !WMTOcclusionStateIsOccluded(&s));
    WMTOcclusionStateDestroy(&s);
  }

  if (failures) return 1;
  std::puts("window_occlusion: all cases passed");
  return 0;
}
