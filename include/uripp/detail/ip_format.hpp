#pragma once

#include "uripp/detail/ascii.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace uripp::detail {

inline constexpr std::size_t max_ipv4_text_length = 15;
inline constexpr std::size_t max_ipv6_text_length = 39;

/// Writes the text of ipv4_address::to_string at `out`, which has max_ipv4_text_length writable bytes, and returns
/// the end of it.
constexpr auto write_ipv4(const std::array<std::uint8_t, 4>& octets, char* out) noexcept -> char*;

/// Writes a 16-bit group in lowercase hexadecimal without leading zeros.
constexpr auto write_hex_group(unsigned int group, char* out) noexcept -> char*;

/// Writes the text of ipv6_address::to_string at `out`, which has max_ipv6_text_length writable bytes, and returns
/// the end of it.
constexpr auto write_ipv6(const std::array<std::uint8_t, 16>& octets, char* out) noexcept -> char*;

} // namespace uripp::detail

#include "uripp/detail/impl/ip_format.ipp"
