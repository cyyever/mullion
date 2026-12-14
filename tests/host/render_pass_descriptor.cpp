#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "winemetal.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>

static MTLRenderPassDescriptor *
build_fast(const WMTRenderPassInfo *info) {
  MTLRenderPassDescriptor *descriptor = [[MTLRenderPassDescriptor alloc] init];
  MTLRenderPassColorAttachmentDescriptorArray *colorAttachments = descriptor.colorAttachments;
  for (unsigned i = 0; i < 8; i++) {
    if (!info->colors[i].texture)
      continue;
    MTLRenderPassColorAttachmentDescriptor *att = colorAttachments[i];
    att.texture = (__bridge id<MTLTexture>)(void *)info->colors[i].texture;
    att.level = info->colors[i].level;
    att.slice = info->colors[i].slice;
    att.depthPlane = info->colors[i].depth_plane;
    att.loadAction = (MTLLoadAction)info->colors[i].load_action;
    att.storeAction = (MTLStoreAction)info->colors[i].store_action;
    if (info->colors[i].load_action == WMTLoadActionClear) {
      att.clearColor = MTLClearColorMake(
          info->colors[i].clear_color.r, info->colors[i].clear_color.g, info->colors[i].clear_color.b,
          info->colors[i].clear_color.a
      );
    }
    if (info->colors[i].resolve_texture) {
      att.resolveTexture = (__bridge id<MTLTexture>)(void *)info->colors[i].resolve_texture;
      att.resolveLevel = info->colors[i].resolve_level;
      att.resolveSlice = info->colors[i].resolve_slice;
      att.resolveDepthPlane = info->colors[i].resolve_depth_plane;
    }
  }
  return descriptor;
}

static MTLRenderPassDescriptor *
build_legacy(const WMTRenderPassInfo *info) {
  MTLRenderPassDescriptor *descriptor = [[MTLRenderPassDescriptor alloc] init];
  for (unsigned i = 0; i < 8; i++) {
    descriptor.colorAttachments[i].clearColor = MTLClearColorMake(
        info->colors[i].clear_color.r, info->colors[i].clear_color.g, info->colors[i].clear_color.b,
        info->colors[i].clear_color.a
    );
    descriptor.colorAttachments[i].level = info->colors[i].level;
    descriptor.colorAttachments[i].slice = info->colors[i].slice;
    descriptor.colorAttachments[i].depthPlane = info->colors[i].depth_plane;
    descriptor.colorAttachments[i].texture = (__bridge id<MTLTexture>)(void *)info->colors[i].texture;
    descriptor.colorAttachments[i].loadAction = (MTLLoadAction)info->colors[i].load_action;
    descriptor.colorAttachments[i].storeAction = (MTLStoreAction)info->colors[i].store_action;
    descriptor.colorAttachments[i].resolveTexture = (__bridge id<MTLTexture>)(void *)info->colors[i].resolve_texture;
    descriptor.colorAttachments[i].resolveLevel = info->colors[i].resolve_level;
    descriptor.colorAttachments[i].resolveSlice = info->colors[i].resolve_slice;
    descriptor.colorAttachments[i].resolveDepthPlane = info->colors[i].resolve_depth_plane;
  }
  return descriptor;
}

int
main(int argc, char **argv) {
  @autoreleasepool {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    assert(device != nil);

    MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                  width:32
                                                                                 height:32
                                                                              mipmapped:YES];
    td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    td.storageMode = MTLStorageModePrivate;
    id<MTLTexture> rt0 = [device newTextureWithDescriptor:td];
    id<MTLTexture> rt3 = [device newTextureWithDescriptor:td];

    MTLTextureDescriptor *msaaTd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                      width:32
                                                                                     height:32
                                                                                  mipmapped:NO];
    msaaTd.textureType = MTLTextureType2DMultisample;
    msaaTd.sampleCount = 4;
    msaaTd.usage = MTLTextureUsageRenderTarget;
    msaaTd.storageMode = MTLStorageModePrivate;
    id<MTLTexture> msaa = [device newTextureWithDescriptor:msaaTd];

    // 1. Sparse MRT (slots 0 + 3) + clear + load + real Metal encoder creation.
    WMTRenderPassInfo info{};
    info.colors[0].texture = (obj_handle_t)(__bridge void *)rt0;
    info.colors[0].level = 1;
    info.colors[0].load_action = WMTLoadActionClear;
    info.colors[0].store_action = WMTStoreActionStore;
    info.colors[0].clear_color = {0.25, 0.5, 0.75, 1.0};

    info.colors[3].texture = (obj_handle_t)(__bridge void *)rt3;
    info.colors[3].load_action = WMTLoadActionLoad;
    info.colors[3].store_action = WMTStoreActionStore;

    MTLRenderPassDescriptor *fast = build_fast(&info);
    assert(fast.colorAttachments[0].texture == rt0);
    assert(fast.colorAttachments[0].level == 1);
    assert(fast.colorAttachments[0].loadAction == MTLLoadActionClear);
    assert(fast.colorAttachments[0].clearColor.red == 0.25);
    assert(fast.colorAttachments[0].clearColor.blue == 0.75);
    assert(fast.colorAttachments[1].texture == nil);
    assert(fast.colorAttachments[2].texture == nil);
    assert(fast.colorAttachments[3].texture == rt3);
    assert(fast.colorAttachments[3].loadAction == MTLLoadActionLoad);
    assert(fast.colorAttachments[7].texture == nil);

    id<MTLCommandQueue> queue = [device newCommandQueue];
    id<MTLCommandBuffer> cmd = [queue commandBuffer];
    id<MTLRenderCommandEncoder> enc = [cmd renderCommandEncoderWithDescriptor:fast];
    assert(enc != nil);
    [enc endEncoding];

    // 2. MSAA resolve attachment.
    WMTRenderPassInfo msaaInfo{};
    msaaInfo.colors[0].texture = (obj_handle_t)(__bridge void *)msaa;
    msaaInfo.colors[0].load_action = WMTLoadActionClear;
    msaaInfo.colors[0].store_action = WMTStoreActionMultisampleResolve;
    msaaInfo.colors[0].resolve_texture = (obj_handle_t)(__bridge void *)rt0;
    msaaInfo.colors[0].resolve_level = 0;
    MTLRenderPassDescriptor *msaaPass = build_fast(&msaaInfo);
    assert(msaaPass.colorAttachments[0].texture == msaa);
    assert(msaaPass.colorAttachments[0].resolveTexture == rt0);
    id<MTLRenderCommandEncoder> msaaEnc = [cmd renderCommandEncoderWithDescriptor:msaaPass];
    assert(msaaEnc != nil);
    [msaaEnc endEncoding];
    [cmd commit];
    [cmd waitUntilCompleted];

    // 3. Optional micro-benchmark (--bench) comparing legacy 8-slot vs fast 1-slot path.
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
      WMTRenderPassInfo single{};
      single.colors[0].texture = (obj_handle_t)(__bridge void *)rt0;
      single.colors[0].load_action = WMTLoadActionLoad;
      single.colors[0].store_action = WMTStoreActionStore;
      constexpr int N = 20000;
      auto t0 = std::chrono::steady_clock::now();
      for (int i = 0; i < N; i++) {
        @autoreleasepool {
          (void)build_legacy(&single);
        }
      }
      auto t1 = std::chrono::steady_clock::now();
      for (int i = 0; i < N; i++) {
        @autoreleasepool {
          (void)build_fast(&single);
        }
      }
      auto t2 = std::chrono::steady_clock::now();
      MTLRenderPassDescriptor *tls = [[MTLRenderPassDescriptor alloc] init];
      MTLRenderPassColorAttachmentDescriptorArray *tlsColors = tls.colorAttachments;
      for (int i = 0; i < N; i++) {
        MTLRenderPassColorAttachmentDescriptor *att = tlsColors[0];
        att.texture = rt0;
        att.loadAction = MTLLoadActionLoad;
        att.storeAction = MTLStoreActionStore;
        att.texture = nil;
      }
      auto t3 = std::chrono::steady_clock::now();
      double legacy_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
      double fast_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
      double tls_ms = std::chrono::duration<double, std::milli>(t3 - t2).count();
      std::printf("legacy=%.2f ms  fast=%.2f ms (%.2fx)  tls-reuse=%.2f ms (%.2fx vs legacy)\n",
                  legacy_ms, fast_ms, legacy_ms / fast_ms, tls_ms, legacy_ms / tls_ms);
    }

    std::puts("PASS: render_pass_descriptor (sparse MRT, clear/load, MSAA resolve)");
  }
  return 0;
}
