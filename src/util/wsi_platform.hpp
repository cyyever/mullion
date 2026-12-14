#pragma once
#include <cstddef>
#include <memory>

namespace mullion::wsi {

void *aligned_malloc(size_t size, size_t alignment);

void aligned_free(void *ptr);

struct AlignedDeleter {
  void operator()(void *ptr) const noexcept { aligned_free(ptr); }
};

template <typename T = void> using AlignedPtr = std::unique_ptr<T, AlignedDeleter>;

template <typename T = void> inline AlignedPtr<T> make_aligned(size_t size, size_t alignment) noexcept {
  return AlignedPtr<T>(static_cast<T *>(aligned_malloc(size, alignment)));
}

}; // namespace mullion::wsi