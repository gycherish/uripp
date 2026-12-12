#pragma once

#include "uripp/detail/ascii.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace uripp::detail {

inline constexpr std::size_t max_ipv4_text_length = 15;
inline constexpr std::size_t max_ipv6_text_length = 39;

/// Whether 16 bytes are an IPv4-mapped address, in ::ffff:0:0/96: bytes 0 to 9 are 0, bytes 10 and 11 are 0xFF (RFC
/// 4291 section 2.5.5.2).
constexpr auto is_v4_mapped(const std::array<std::uint8_t, 16>& octets) noexcept -> bool;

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
