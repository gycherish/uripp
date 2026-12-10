#pragma once

#include "uripp/detail/ip_format.hpp"

#include <array>
#include <compare>
#include <cstdint>
#include <string>

namespace uripp {

/// An IPv4 address: 4 bytes in network byte order.
class ipv4_address {
public:
    /// The address 0.0.0.0.
    constexpr ipv4_address() noexcept = default;

    /// From 4 bytes in network byte order: octets[0] is the first number of the dotted text.
    constexpr explicit ipv4_address(const std::array<std::uint8_t, 4>& octets) noexcept : m_bytes{octets} {}

    /// From a 32-bit number whose most significant byte is the first number: 0x7F000001 is 127.0.0.1.
    constexpr explicit ipv4_address(std::uint32_t value) noexcept
        : m_bytes{static_cast<std::uint8_t>(value >> 24U), static_cast<std::uint8_t>(value >> 16U),
              static_cast<std::uint8_t>(value >> 8U), static_cast<std::uint8_t>(value)} {}

    [[nodiscard]] constexpr auto bytes() const noexcept -> std::array<std::uint8_t, 4> { return m_bytes; }

    /// The 32-bit number whose most significant byte is the first number; the inverse of the constructor from one.
    [[nodiscard]] constexpr auto to_uint() const noexcept -> std::uint32_t {
        return (std::uint32_t{m_bytes[0]} << 24U) | (std::uint32_t{m_bytes[1]} << 16U) |
            (std::uint32_t{m_bytes[2]} << 8U) | std::uint32_t{m_bytes[3]};
    }

    /// Dotted decimal without leading zeros, such as "192.0.2.1"; at most 15 bytes.
    [[nodiscard]] auto to_string() const -> std::string;

    friend constexpr auto operator==(const ipv4_address& a, const ipv4_address& b) noexcept -> bool = default;
    /// Byte by byte, which is the order of the numbers.
    friend constexpr auto operator<=>(const ipv4_address& a, const ipv4_address& b) noexcept
        -> std::strong_ordering = default;

private:
    std::array<std::uint8_t, 4> m_bytes{};
};

/// An IPv6 address: 16 bytes in network byte order.
class ipv6_address {
public:
    /// The address "::".
    constexpr ipv6_address() noexcept = default;

    constexpr explicit ipv6_address(const std::array<std::uint8_t, 16>& octets) noexcept : m_bytes{octets} {}

    [[nodiscard]] constexpr auto bytes() const noexcept -> std::array<std::uint8_t, 16> { return m_bytes; }

    /// The RFC 5952 text, without brackets: leading zeros dropped, the longest run of two or more zero groups (the
    /// first of equal runs) written "::", lowercase hexadecimal; an IPv4-mapped address (::ffff:0:0/96) ends in
    /// dotted decimal, as "::ffff:192.0.2.1".
    [[nodiscard]] auto to_string() const -> std::string;

    friend constexpr auto operator==(const ipv6_address& a, const ipv6_address& b) noexcept -> bool = default;
    friend constexpr auto operator<=>(const ipv6_address& a, const ipv6_address& b) noexcept
        -> std::strong_ordering = default;

private:
    std::array<std::uint8_t, 16> m_bytes{};
};

} // namespace uripp

#include "uripp/impl/ip_address.ipp"
