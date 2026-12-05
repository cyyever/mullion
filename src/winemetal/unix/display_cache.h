#pragma once

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "../winemetal.h"

#define WMT_DISPLAY_CACHE_CAPACITY 16u
#define WMT_DISPLAY_CACHE_TTL_NS 2000000000ULL

struct WMTDisplayDescCacheEntry {
  uint32_t display_id;
  uint64_t generation;
  uint64_t timestamp_ns;
  struct WMTDisplayDescription desc;
  bool valid;
};

struct WMTDisplayCache {
  pthread_mutex_t mutex;
  uint64_t generation;
  uint32_t secondary_display_id;
  uint64_t secondary_generation;
  bool secondary_valid;
  struct WMTDisplayDescCacheEntry entries[WMT_DISPLAY_CACHE_CAPACITY];
};

static inline void
WMTDisplayCacheInit(struct WMTDisplayCache *cache) {
  memset(cache, 0, sizeof(*cache));
  pthread_mutex_init(&cache->mutex, NULL);
  cache->generation = 1;
}

static inline void
WMTDisplayCacheDestroy(struct WMTDisplayCache *cache) {
  pthread_mutex_destroy(&cache->mutex);
}

static inline void
WMTDisplayCacheInvalidate(struct WMTDisplayCache *cache) {
  pthread_mutex_lock(&cache->mutex);
  cache->generation++;
  if (cache->generation == 0)
    cache->generation = 1;
  cache->secondary_valid = false;
  pthread_mutex_unlock(&cache->mutex);
}

static inline bool
WMTDisplayCacheLookup(
    struct WMTDisplayCache *cache, uint32_t display_id, uint64_t now_ns, uint64_t ttl_ns,
    struct WMTDisplayDescription *out_desc, uint64_t *out_generation
) {
  pthread_mutex_lock(&cache->mutex);
  uint64_t gen = cache->generation;
  for (uint32_t i = 0; i < WMT_DISPLAY_CACHE_CAPACITY; i++) {
    const struct WMTDisplayDescCacheEntry *entry = &cache->entries[i];
    if (entry->valid && entry->display_id == display_id && entry->generation == gen &&
        now_ns >= entry->timestamp_ns && (now_ns - entry->timestamp_ns) < ttl_ns) {
      if (out_desc)
        *out_desc = entry->desc;
      if (out_generation)
        *out_generation = gen;
      pthread_mutex_unlock(&cache->mutex);
      return true;
    }
  }
  if (out_generation)
    *out_generation = gen;
  pthread_mutex_unlock(&cache->mutex);
  return false;
}

static inline void
WMTDisplayCacheStore(
    struct WMTDisplayCache *cache, uint32_t display_id, uint64_t observed_generation, uint64_t now_ns,
    const struct WMTDisplayDescription *desc
) {
  if (!desc)
    return;
  pthread_mutex_lock(&cache->mutex);
  if (observed_generation != cache->generation) {
    pthread_mutex_unlock(&cache->mutex);
    return;
  }
  uint32_t slot = WMT_DISPLAY_CACHE_CAPACITY;
  uint32_t free_slot = WMT_DISPLAY_CACHE_CAPACITY;
  uint32_t oldest_slot = 0;
  uint64_t oldest_ts = UINT64_MAX;
  for (uint32_t i = 0; i < WMT_DISPLAY_CACHE_CAPACITY; i++) {
    const struct WMTDisplayDescCacheEntry *entry = &cache->entries[i];
    if (entry->valid && entry->display_id == display_id) {
      slot = i;
      break;
    }
    if (free_slot == WMT_DISPLAY_CACHE_CAPACITY && (!entry->valid || entry->generation != cache->generation)) {
      free_slot = i;
    }
    if (entry->timestamp_ns < oldest_ts) {
      oldest_ts = entry->timestamp_ns;
      oldest_slot = i;
    }
  }
  if (slot == WMT_DISPLAY_CACHE_CAPACITY)
    slot = (free_slot != WMT_DISPLAY_CACHE_CAPACITY) ? free_slot : oldest_slot;
  cache->entries[slot].display_id = display_id;
  cache->entries[slot].generation = observed_generation;
  cache->entries[slot].timestamp_ns = now_ns;
  cache->entries[slot].desc = *desc;
  cache->entries[slot].valid = true;
  pthread_mutex_unlock(&cache->mutex);
}

static inline bool
WMTDisplayCacheLookupSecondary(
    struct WMTDisplayCache *cache, uint32_t *out_display_id, uint64_t *out_generation
) {
  pthread_mutex_lock(&cache->mutex);
  uint64_t gen = cache->generation;
  if (cache->secondary_valid && cache->secondary_generation == gen) {
    if (out_display_id)
      *out_display_id = cache->secondary_display_id;
    if (out_generation)
      *out_generation = gen;
    pthread_mutex_unlock(&cache->mutex);
    return true;
  }
  if (out_generation)
    *out_generation = gen;
  pthread_mutex_unlock(&cache->mutex);
  return false;
}

static inline void
WMTDisplayCacheStoreSecondary(
    struct WMTDisplayCache *cache, uint64_t observed_generation, uint32_t display_id
) {
  pthread_mutex_lock(&cache->mutex);
  if (observed_generation == cache->generation) {
    cache->secondary_display_id = display_id;
    cache->secondary_generation = observed_generation;
    cache->secondary_valid = true;
  }
  pthread_mutex_unlock(&cache->mutex);
}
