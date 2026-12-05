// contract: WMTDisplayCache caches per-display descriptions and secondary display IDs across threads,
// honors TTL boundaries, invalidates immediately on display reconfiguration, rejects stale slow-path
// writes from superseded generations, and evicts the oldest entry when full.
#include <array>
#include <atomic>
#include <cstdio>
#include <thread>

#include "unix/display_cache.h"

namespace {

std::atomic<int> failures{0};

void
expect(bool cond, const char *msg) {
  if (!cond) {
    (void)std::fprintf(stderr, "FAIL: %s\n", msg);
    failures.fetch_add(1, std::memory_order_relaxed);
  }
}

WMTDisplayDescription
make_desc(double hz, float edr, float rx) {
  WMTDisplayDescription d{};
  d.refresh_rate = hz;
  d.maximum_edr_color_component_value = edr;
  d.maximum_reference_edr_color_component_value = edr * 0.5f;
  d.maximum_potential_edr_color_component_value = edr * 1.5f;
  d.red_primaries[0] = rx;
  d.red_primaries[1] = 0.33f;
  d.green_primaries[0] = 0.30f;
  d.green_primaries[1] = 0.60f;
  d.blue_primaries[0] = 0.15f;
  d.blue_primaries[1] = 0.06f;
  d.white_points[0] = 0.3127f;
  d.white_points[1] = 0.3290f;
  return d;
}

bool
desc_equal(const WMTDisplayDescription &a, const WMTDisplayDescription &b) {
  return a.refresh_rate == b.refresh_rate &&
         a.maximum_edr_color_component_value == b.maximum_edr_color_component_value &&
         a.maximum_reference_edr_color_component_value == b.maximum_reference_edr_color_component_value &&
         a.maximum_potential_edr_color_component_value == b.maximum_potential_edr_color_component_value &&
         a.red_primaries[0] == b.red_primaries[0] && a.red_primaries[1] == b.red_primaries[1] &&
         a.white_points[0] == b.white_points[0] && a.white_points[1] == b.white_points[1];
}

void
test_basic_hit_miss_and_ttl() {
  WMTDisplayCache cache;
  WMTDisplayCacheInit(&cache);

  WMTDisplayDescription out{};
  uint64_t gen = 0;
  expect(!WMTDisplayCacheLookup(&cache, 100, 1000, WMT_DISPLAY_CACHE_TTL_NS, &out, &gen), "initial miss");
  expect(gen == 1, "initial generation is 1");

  const auto d1 = make_desc(60.0, 2.0f, 0.64f);
  WMTDisplayCacheStore(&cache, 100, gen, 1000, &d1);

  expect(WMTDisplayCacheLookup(&cache, 100, 1000, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "immediate hit");
  expect(desc_equal(out, d1), "cached description matches");

  // Just before TTL expires: hit
  expect(
      WMTDisplayCacheLookup(&cache, 100, 1000 + WMT_DISPLAY_CACHE_TTL_NS - 1, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr),
      "hit at ttl-1"
  );
  // Exactly at TTL: miss
  expect(
      !WMTDisplayCacheLookup(&cache, 100, 1000 + WMT_DISPLAY_CACHE_TTL_NS, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr),
      "miss at ttl"
  );
  // Clock earlier than stored timestamp: miss (no uint64 underflow)
  expect(!WMTDisplayCacheLookup(&cache, 100, 500, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "miss on backward time");
  // Zero TTL: always miss
  expect(!WMTDisplayCacheLookup(&cache, 100, 1000, 0, &out, nullptr), "miss on zero ttl");

  WMTDisplayCacheDestroy(&cache);
}

void
test_invalidation_and_stale_write_rejection() {
  WMTDisplayCache cache;
  WMTDisplayCacheInit(&cache);

  WMTDisplayDescription out{};
  uint64_t gen1 = 0;
  expect(!WMTDisplayCacheLookup(&cache, 1, 100, WMT_DISPLAY_CACHE_TTL_NS, &out, &gen1), "miss before store");
  const auto d_old = make_desc(60.0, 1.0f, 0.64f);
  WMTDisplayCacheStore(&cache, 1, gen1, 100, &d_old);
  expect(WMTDisplayCacheLookup(&cache, 1, 200, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "hit before reconfig");

  // Simulate display reconfiguration while another thread was in-flight with gen1
  WMTDisplayCacheInvalidate(&cache);
  expect(!WMTDisplayCacheLookup(&cache, 1, 200, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "miss after invalidate");

  // Stale write using gen1 must be rejected
  WMTDisplayCacheStore(&cache, 1, gen1, 250, &d_old);
  uint64_t gen2 = 0;
  expect(!WMTDisplayCacheLookup(&cache, 1, 250, WMT_DISPLAY_CACHE_TTL_NS, &out, &gen2), "stale write ignored");
  expect(gen2 == gen1 + 1, "generation incremented");

  // Fresh write using gen2 succeeds
  const auto d_new = make_desc(120.0, 3.0f, 0.68f);
  WMTDisplayCacheStore(&cache, 1, gen2, 300, &d_new);
  expect(WMTDisplayCacheLookup(&cache, 1, 350, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "hit after fresh store");
  expect(desc_equal(out, d_new), "fresh description stored");

  WMTDisplayCacheDestroy(&cache);
}

void
test_secondary_display_cache() {
  WMTDisplayCache cache;
  WMTDisplayCacheInit(&cache);

  uint32_t sec_id = 999;
  uint64_t gen = 0;
  expect(!WMTDisplayCacheLookupSecondary(&cache, &sec_id, &gen), "secondary initial miss");

  // Storing 0 (no secondary monitor) is a valid cached negative result
  WMTDisplayCacheStoreSecondary(&cache, gen, 0);
  sec_id = 999;
  expect(WMTDisplayCacheLookupSecondary(&cache, &sec_id, nullptr), "secondary cached zero hit");
  expect(sec_id == 0, "secondary id is 0");

  // Invalidate clears secondary cache and rejects stale store
  WMTDisplayCacheInvalidate(&cache);
  expect(!WMTDisplayCacheLookupSecondary(&cache, &sec_id, nullptr), "secondary invalidated");
  WMTDisplayCacheStoreSecondary(&cache, gen, 42);
  uint64_t gen2 = 0;
  expect(!WMTDisplayCacheLookupSecondary(&cache, &sec_id, &gen2), "secondary stale store ignored");

  WMTDisplayCacheStoreSecondary(&cache, gen2, 42);
  expect(WMTDisplayCacheLookupSecondary(&cache, &sec_id, nullptr) && sec_id == 42, "secondary updated to 42");

  WMTDisplayCacheDestroy(&cache);
}

void
test_eviction_oldest() {
  WMTDisplayCache cache;
  WMTDisplayCacheInit(&cache);

  const uint64_t gen = 1;
  // Fill all 16 slots with ascending timestamps: display 1 is oldest (ts=10)
  for (uint32_t i = 1; i <= WMT_DISPLAY_CACHE_CAPACITY; i++) {
    const auto d = make_desc(60.0 + i, 1.0f, 0.6f);
    WMTDisplayCacheStore(&cache, i, gen, i * 10ULL, &d);
  }
  // Insert display 17 -> should evict display 1 (oldest)
  const auto d17 = make_desc(144.0, 2.5f, 0.67f);
  WMTDisplayCacheStore(&cache, 17, gen, 200ULL, &d17);

  WMTDisplayDescription out{};
  expect(!WMTDisplayCacheLookup(&cache, 1, 200ULL, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "oldest display evicted");
  expect(WMTDisplayCacheLookup(&cache, 17, 200ULL, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "new display present");
  expect(desc_equal(out, d17), "new display data intact");
  expect(WMTDisplayCacheLookup(&cache, 2, 200ULL, WMT_DISPLAY_CACHE_TTL_NS, &out, nullptr), "second oldest retained");

  WMTDisplayCacheDestroy(&cache);
}

void
test_concurrent_stress() {
  WMTDisplayCache cache;
  WMTDisplayCacheInit(&cache);
  std::atomic<bool> stop{false};

  std::array<std::thread, 6> threads{};
  for (size_t t = 0; t < threads.size(); t++) {
    threads[t] = std::thread([&cache, t]() {
      for (int i = 0; i < 4000; i++) {
        const uint32_t disp = static_cast<uint32_t>((static_cast<int>(t) + i) % 20) + 1;
        const uint64_t now = static_cast<uint64_t>(i) * 100000ULL;
        WMTDisplayDescription out{};
        uint64_t gen = 0;
        if (!WMTDisplayCacheLookup(&cache, disp, now, WMT_DISPLAY_CACHE_TTL_NS, &out, &gen)) {
          const auto d = make_desc(60.0 + disp, 1.5f, 0.64f);
          WMTDisplayCacheStore(&cache, disp, gen, now, &d);
        } else if (out.refresh_rate != 60.0 + disp) {
          (void)std::fprintf(stderr, "FAIL: torn read for display %u: %.1f\n", disp, out.refresh_rate);
          failures.fetch_add(1, std::memory_order_relaxed);
        }
        uint32_t sec = 0;
        uint64_t sgen = 0;
        if (!WMTDisplayCacheLookupSecondary(&cache, &sec, &sgen))
          WMTDisplayCacheStoreSecondary(&cache, sgen, 2);
      }
    });
  }

  std::thread invalidator([&cache, &stop]() {
    while (!stop.load(std::memory_order_relaxed)) {
      WMTDisplayCacheInvalidate(&cache);
      std::this_thread::yield();
    }
  });

  for (auto &th : threads)
    th.join();
  stop.store(true, std::memory_order_relaxed);
  invalidator.join();

  WMTDisplayCacheDestroy(&cache);
}

} // namespace

int
main() {
  test_basic_hit_miss_and_ttl();
  test_invalidation_and_stale_write_rejection();
  test_secondary_display_cache();
  test_eviction_oldest();
  test_concurrent_stress();
  if (failures.load(std::memory_order_relaxed) == 0)
    (void)std::printf("PASS: host_display_cache\n");
  return failures.load(std::memory_order_relaxed) ? 1 : 0;
}
