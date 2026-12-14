/*
 * This file is part of DXMT, Copyright (c) 2023 Feifan He
 *
 * Derived from a part of DXVK (originally under zlib License),
 * Copyright (c) 2017 Philip Rebohle
 * Copyright (c) 2019 Joshua Ashton
 *
 * See <https://github.com/doitsujin/dxvk/blob/master/LICENSE>
 */
#pragma once

#include <type_traits>
#include <utility>

namespace mullion {

template <typename T> class Flags {

public:
  using IntType = std::underlying_type_t<T>;

  constexpr Flags() noexcept = default;

  constexpr Flags(IntType t) noexcept : m_bits(t) {}

  template <typename... Tx> constexpr Flags(T f, Tx... fx) noexcept { this->set(f, fx...); }

  template <typename... Tx> constexpr void set(Tx... fx) noexcept { m_bits |= bits(fx...); }

  constexpr void set(Flags flags) noexcept { m_bits |= flags.m_bits; }

  template <typename... Tx> constexpr void clr(Tx... fx) noexcept { m_bits &= ~bits(fx...); }

  constexpr void clr(Flags flags) noexcept { m_bits &= ~flags.m_bits; }

  template <typename... Tx> constexpr bool any(Tx... fx) const noexcept { return (m_bits & bits(fx...)) != 0; }

  template <typename... Tx> constexpr bool all(Tx... fx) const noexcept {
    const IntType mask = bits(fx...);
    return (m_bits & mask) == mask;
  }

  constexpr bool test(T f) const noexcept { return this->any(f); }

  constexpr void clrAll() noexcept { m_bits = 0; }

  constexpr IntType raw() const noexcept { return m_bits; }

  constexpr Flags operator&(const Flags &other) const noexcept { return Flags(m_bits & other.m_bits); }

  constexpr Flags operator|(const Flags &other) const noexcept { return Flags(m_bits | other.m_bits); }

  constexpr Flags operator^(const Flags &other) const noexcept { return Flags(m_bits ^ other.m_bits); }

  constexpr bool operator==(const Flags &) const noexcept = default;

private:
  IntType m_bits = 0;

  static constexpr IntType bit(T f) noexcept { return IntType(1) << std::to_underlying(f); }

  template <typename... Tx> static constexpr IntType bits(Tx... fx) noexcept { return (bit(fx) | ... | IntType(0)); }
};
} // namespace mullion
