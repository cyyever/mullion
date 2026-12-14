#pragma once
#include <type_traits>
#include <utility>

template <typename T>
  requires std::is_enum_v<T>
constexpr T
operator|(T lhs, T rhs) {
  return static_cast<T>(std::to_underlying(lhs) | std::to_underlying(rhs));
}

template <typename T>
  requires std::is_enum_v<T>
constexpr T
operator&(T lhs, T rhs) {
  return static_cast<T>(std::to_underlying(lhs) & std::to_underlying(rhs));
}

template <typename T>
  requires std::is_enum_v<T>
constexpr T
operator~(T lhs) {
  return static_cast<T>(~std::to_underlying(lhs));
}

template <typename T>
  requires std::is_enum_v<T>
constexpr bool
any_bit_set(T lhs) {
  return std::to_underlying(lhs) != 0;
}

template <typename T>
  requires std::is_enum_v<T>
constexpr T &
operator|=(T &lhs, T rhs) {
  lhs = lhs | rhs;
  return lhs;
}
