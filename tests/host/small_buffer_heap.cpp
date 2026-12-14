#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

int
main(int argc, char **argv) {
  @autoreleasepool {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    assert(device != nil);

    MTLHeapDescriptor *hd = [[MTLHeapDescriptor alloc] init];
    hd.size = 4ull * 1024 * 1024;
    hd.type = MTLHeapTypeAutomatic;
    hd.storageMode = MTLStorageModeShared;
    hd.cpuCacheMode = MTLCPUCacheModeDefaultCache;
    hd.hazardTrackingMode = MTLHazardTrackingModeDefault;
    id<MTLHeap> heap = [device newHeapWithDescriptor:hd];
    assert(heap != nil);

    // 1. Allocate 1,000 small buffers (256B..4KB), write unique patterns, verify no overlap.
    constexpr size_t kCount = 1000;
    @autoreleasepool {
      std::vector<id<MTLBuffer>> bufs;
      bufs.reserve(kCount);
      for (size_t i = 0; i < kCount; ++i) {
        NSUInteger len = 256 + (i % 16) * 256;
        id<MTLBuffer> b = [heap newBufferWithLength:len options:MTLResourceStorageModeShared];
        assert(b != nil);
        assert(b.gpuAddress != 0);
        assert(b.contents != nullptr);
        auto *p = static_cast<uint64_t *>(b.contents);
        p[0] = 0xCAFE000000000000ull | i;
        p[len / sizeof(uint64_t) - 1] = 0xBEEF000000000000ull | i;
        bufs.push_back(b);
      }
      for (size_t i = 0; i < kCount; ++i) {
        NSUInteger len = bufs[i].length;
        auto *p = static_cast<const uint64_t *>(bufs[i].contents);
        assert(p[0] == (0xCAFE000000000000ull | i));
        assert(p[len / sizeof(uint64_t) - 1] == (0xBEEF000000000000ull | i));
      }

      // 2. Buffer-backed texture view (TBuffer / SRV) works on a heap-backed buffer.
      MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                                                    width:16
                                                                                   height:16
                                                                                mipmapped:NO];
      td.storageMode = MTLStorageModeShared;
      td.usage = MTLTextureUsageShaderRead;
      NSUInteger bpr = [device minimumLinearTextureAlignmentForPixelFormat:MTLPixelFormatRGBA8Unorm];
      NSUInteger rowBytes = ((16 * 4 + bpr - 1) / bpr) * bpr;
      id<MTLBuffer> texBuf = [heap newBufferWithLength:rowBytes * 16 options:MTLResourceStorageModeShared];
      assert(texBuf != nil);
      id<MTLTexture> tex = [texBuf newTextureWithDescriptor:td offset:0 bytesPerRow:rowBytes];
      assert(tex != nil);
    }

    // 3. After releasing all 1,000 buffers, the same 4 MiB heap reclaims space for another 1,000.
    {
      std::vector<id<MTLBuffer>> bufs;
      bufs.reserve(kCount);
      for (size_t i = 0; i < kCount; ++i) {
        id<MTLBuffer> b = [heap newBufferWithLength:2048 options:MTLResourceStorageModeShared];
        assert(b != nil);
        bufs.push_back(b);
      }
    }

    // 4. Optional benchmark (--bench): device.newBuffer vs MTLHeapTypeAutomatic.newBuffer.
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
      constexpr size_t N = 2000;
      auto t0 = std::chrono::steady_clock::now();
      {
        std::vector<id<MTLBuffer>> v;
        v.reserve(N);
        for (size_t i = 0; i < N; ++i)
          v.push_back([device newBufferWithLength:1024 options:MTLResourceStorageModeShared]);
      }
      auto t1 = std::chrono::steady_clock::now();
      {
        std::vector<id<MTLBuffer>> v;
        v.reserve(N);
        for (size_t i = 0; i < N; ++i)
          v.push_back([heap newBufferWithLength:1024 options:MTLResourceStorageModeShared]);
      }
      auto t2 = std::chrono::steady_clock::now();
      double dev_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
      double heap_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
      std::printf("device.newBuffer(2000x1KB)=%.2f ms  heap.newBuffer=%.2f ms  speedup=%.2fx\n",
                  dev_ms, heap_ms, dev_ms / heap_ms);
    }

    std::puts("PASS: small_buffer_heap (1000 suballocs, isolation, texture view, reclamation)");
  }
  return 0;
}
