#pragma once
#include "d3d11_device.hpp"
#include <ranges>

namespace mullion {

struct SUBRESOURCE_ENTRY {
  uint32_t SubresourceId;
  uint32_t MipLevel;
  uint32_t ArraySlice;
};

template <typename DescT>
auto
EnumerateSubresources(const DescT &Desc) {
  uint32_t slices = 1;
  if constexpr (requires { Desc.ArraySize; })
    slices = Desc.ArraySize;
  uint32_t mips = Desc.MipLevels;
  return std::views::iota(0u, slices * mips) | std::views::transform([mips](uint32_t i) {
           return SUBRESOURCE_ENTRY{i, i % mips, i / mips};
         });
}

} // namespace mullion