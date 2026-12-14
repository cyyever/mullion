// Usage: bench_air_pipeline <shader1.dxbc> [shader2.dxbc ...]
// Measures end-to-end SM50Compile (DXBC/DXIL -> AIR opt -> metallib) latency
// and throughput, both single-threaded and multi-threaded.
#include "airconv_public.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <print>
#include <thread>
#include <vector>

struct LoadedShader {
  std::string name;
  std::vector<uint8_t> bytes;
  sm50_shader_t handle = nullptr;
};

static size_t
compileOnce(sm50_shader_t shader, SM50_SHADER_METAL_VERSION version) {
  SM50_SHADER_COMMON_DATA data{};
  data.type = SM50_SHADER_COMMON;
  data.metal_version = version;
  sm50_bitcode_t bitcode = nullptr;
  sm50_error_t error = nullptr;
  if (SM50Compile(shader, reinterpret_cast<SM50_SHADER_COMPILATION_ARGUMENT_DATA *>(&data), "main", &bitcode, &error)) {
    std::println(stderr, "SM50Compile failed: {}", error ? SM50GetErrorMessageString(error) : "unknown error");
    if (error)
      SM50FreeError(error);
    std::exit(1);
  }
  SM50_COMPILED_BITCODE compiled{};
  SM50GetCompiledBitcode(bitcode, &compiled);
  size_t size = compiled.Size;
  SM50DestroyBitcode(bitcode);
  return size;
}

static double
median(std::vector<double> v) {
  std::ranges::sort(v);
  const size_t n = v.size();
  return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) * 0.5;
}

int
main(int argc, char **argv) {
  if (argc < 2) {
    std::println(stderr, "usage: {} <shader1.dxbc> [shader2.dxbc ...]", argv[0]);
    return 1;
  }

  std::vector<LoadedShader> shaders;
  shaders.reserve(argc - 1);
  for (int i = 1; i < argc; ++i) {
    std::ifstream file(argv[i], std::ios::binary);
    std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.empty()) {
      std::println(stderr, "failed to read {}", argv[i]);
      return 1;
    }
    sm50_shader_t handle = nullptr;
    sm50_error_t error = nullptr;
    if (SM50Initialize(bytes.data(), bytes.size(), &handle, nullptr, &error)) {
      std::println(stderr, "{}: {}", argv[i], error ? SM50GetErrorMessageString(error) : "SM50Initialize failed");
      if (error)
        SM50FreeError(error);
      return 1;
    }
    shaders.push_back({.name = argv[i], .bytes = std::move(bytes), .handle = handle});
  }

  // Warmup
  size_t total_bytes = 0;
  for (auto &s : shaders)
    total_bytes += compileOnce(s.handle, SM50_SHADER_METAL_400);

  constexpr int rounds = 15;
  std::vector<double> wall_st, cpu_st;
  wall_st.reserve(rounds);
  cpu_st.reserve(rounds);
  for (int r = 0; r < rounds; ++r) {
    auto c0 = std::clock();
    auto t0 = std::chrono::steady_clock::now();
    size_t bytes = 0;
    for (auto &s : shaders)
      bytes += compileOnce(s.handle, SM50_SHADER_METAL_400);
    wall_st.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    cpu_st.push_back(1000.0 * (std::clock() - c0) / CLOCKS_PER_SEC);
    if (bytes != total_bytes) {
      std::println(stderr, "non-deterministic output size: {} vs {}", bytes, total_bytes);
      return 1;
    }
  }
  std::println("mode=compile-st shaders={} total_bytes={} wall_median_ms={:.3f} cpu_median_ms={:.3f} rounds={}",
               shaders.size(), total_bytes, median(wall_st), median(cpu_st), rounds);

  // Parallel compile across all shaders
  std::vector<double> wall_mt, cpu_mt;
  wall_mt.reserve(rounds);
  cpu_mt.reserve(rounds);
  for (int r = 0; r < rounds; ++r) {
    auto c0 = std::clock();
    auto t0 = std::chrono::steady_clock::now();
    std::vector<std::jthread> threads;
    threads.reserve(shaders.size());
    for (auto &s : shaders) {
      threads.emplace_back([handle = s.handle] {
        (void)compileOnce(handle, SM50_SHADER_METAL_400);
      });
    }
    threads.clear();
    wall_mt.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    cpu_mt.push_back(1000.0 * (std::clock() - c0) / CLOCKS_PER_SEC);
  }
  std::println("mode=compile-mt shaders={} total_bytes={} wall_median_ms={:.3f} cpu_median_ms={:.3f} rounds={}",
               shaders.size(), total_bytes, median(wall_mt), median(cpu_mt), rounds);

  // Cold init + first compile (exercises DXIL single-consumer handoff from SM50Initialize -> SM50Compile)
  for (auto &s : shaders) {
    SM50Destroy(s.handle);
    s.handle = nullptr;
  }
  std::vector<double> wall_cold, cpu_cold;
  wall_cold.reserve(rounds);
  cpu_cold.reserve(rounds);
  for (int r = 0; r < rounds; ++r) {
    auto c0 = std::clock();
    auto t0 = std::chrono::steady_clock::now();
    size_t bytes = 0;
    for (auto &s : shaders) {
      sm50_shader_t handle = nullptr;
      sm50_error_t error = nullptr;
      if (SM50Initialize(s.bytes.data(), s.bytes.size(), &handle, nullptr, &error)) {
        std::println(stderr, "{}: {}", s.name, error ? SM50GetErrorMessageString(error) : "SM50Initialize failed");
        if (error)
          SM50FreeError(error);
        return 1;
      }
      bytes += compileOnce(handle, SM50_SHADER_METAL_400);
      SM50Destroy(handle);
    }
    wall_cold.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    cpu_cold.push_back(1000.0 * (std::clock() - c0) / CLOCKS_PER_SEC);
    if (bytes != total_bytes) {
      std::println(stderr, "cold non-deterministic output size: {} vs {}", bytes, total_bytes);
      return 1;
    }
  }
  std::println("mode=init+compile-cold shaders={} total_bytes={} wall_median_ms={:.3f} cpu_median_ms={:.3f} rounds={}",
               shaders.size(), total_bytes, median(wall_cold), median(cpu_cold), rounds);
  return 0;
}
