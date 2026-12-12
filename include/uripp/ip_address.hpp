#pragma once

#include "uripp/detail/ip_format.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/error.hpp"

#include <array>
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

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

    /// In network byte order: the first number of the dotted text first.
    [[nodiscard]] constexpr auto to_bytes() const noexcept -> std::array<std::uint8_t, 4> { return m_bytes; }

    /// The 32-bit number whose most significant byte is the first number; the inverse of the constructor from one.
    [[nodiscard]] constexpr auto to_uint() const noexcept -> std::uint32_t {
        return (std::uint32_t{m_bytes[0]} << 24U) | (std::uint32_t{m_bytes[1]} << 16U) |
            (std::uint32_t{m_bytes[2]} << 8U) | std::uint32_t{m_bytes[3]};
    }

    /// Dotted decimal without leading zeros, such as "192.0.2.1"; at most 15 bytes.
    [[nodiscard]] auto to_string() const -> std::string;

    /// Anywhere in 127.0.0.0/8, not only 127.0.0.1 (RFC 1122 section 3.2.1.3).
    [[nodiscard]] constexpr auto is_loopback() const noexcept -> bool { return m_bytes[0] == 127; }

    /// Whether it is 0.0.0.0, the default value.
    [[nodiscard]] constexpr auto is_unspecified() const noexcept -> bool { return *this == any(); }

    /// In 224.0.0.0/4, that is 224.0.0.0 to 239.255.255.255 (RFC 5771).
    [[nodiscard]] constexpr auto is_multicast() const noexcept -> bool { return (m_bytes[0] & 0xF0U) == 0xE0U; }

    /// 0.0.0.0.
    [[nodiscard]] static constexpr auto any() noexcept -> ipv4_address { return ipv4_address{}; }

    /// 127.0.0.1.
    [[nodiscard]] static constexpr auto loopback() noexcept -> ipv4_address {
        return ipv4_address{std::uint32_t{0x7F000001}};
    }

    /// 255.255.255.255.
    [[nodiscard]] static constexpr auto broadcast() noexcept -> ipv4_address {
        return ipv4_address{std::uint32_t{0xFFFFFFFF}};
    }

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

    /// The IPv4-mapped address ::ffff:a.b.c.d of `address` (RFC 4291 section 2.5.5.2). It is explicit, so that an IPv4
    /// address never turns into an IPv6 one unnoticed, as in a comparison of the two.
    constexpr explicit ipv6_address(const ipv4_address& address) noexcept;

    [[nodiscard]] constexpr auto to_bytes() const noexcept -> std::array<std::uint8_t, 16> { return m_bytes; }

    /// The RFC 5952 text, without brackets: leading zeros dropped, the longest run of two or more zero groups (the
    /// first of equal runs) written "::", lowercase hexadecimal; an IPv4-mapped address (::ffff:0:0/96) ends in
    /// dotted decimal, as "::ffff:192.0.2.1".
    [[nodiscard]] auto to_string() const -> std::string;

    /// Only ::1 (RFC 4291 section 2.5.3): ::ffff:127.0.0.1 is not.
    [[nodiscard]] constexpr auto is_loopback() const noexcept -> bool { return *this == loopback(); }

    /// Whether it is "::", the default value.
    [[nodiscard]] constexpr auto is_unspecified() const noexcept -> bool { return *this == ipv6_address{}; }

    /// In ::ffff:0:0/96 (RFC 4291 section 2.5.5.2). The deprecated IPv4-compatible ::a.b.c.d is not.
    [[nodiscard]] constexpr auto is_v4_mapped() const noexcept -> bool { return detail::is_v4_mapped(m_bytes); }

    /// ::1.
    [[nodiscard]] static constexpr auto loopback() noexcept -> ipv6_address {
        return ipv6_address{std::array<std::uint8_t, 16>{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}};
    }

    friend constexpr auto operator==(const ipv6_address& a, const ipv6_address& b) noexcept -> bool = default;
    friend constexpr auto operator<=>(const ipv6_address& a, const ipv6_address& b) noexcept
        -> std::strong_ordering = default;

private:
    std::array<std::uint8_t, 16> m_bytes{};
};

/// The address when the whole text is an RFC 3986 IPv4address: four decimal numbers 0 to 255 without leading zeros,
/// separated by '.'; otherwise invalid_ip_literal. It accepts no whitespace, port or other notation such as "0x7f.1"
/// or "2130706433", so it succeeds exactly when the text is a host of kind ipv4. It reads at most 16 bytes.
[[nodiscard]] constexpr auto parse_ipv4_address(std::string_view text) noexcept -> result<ipv4_address>;

/// The address when the whole text is an RFC 3986 IPv6address, without brackets or zone ID; otherwise
/// invalid_ip_literal. It succeeds exactly when "[" text "]" is a host of kind ipv6. It reads at most 51 bytes.
[[nodiscard]] constexpr auto parse_ipv6_address(std::string_view text) noexcept -> result<ipv6_address>;

} // namespace uripp

#include "uripp/impl/ip_address.ipp"
