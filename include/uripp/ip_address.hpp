#pragma once

#include <array>
#include <compare>
#include <cstddef>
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

    [[nodiscard]] constexpr auto bytes() const noexcept -> std::array<std::uint8_t, 4> { return m_bytes; }

    /// The 32-bit number whose most significant byte is the first number; the inverse of the constructor from one.
    [[nodiscard]] constexpr auto to_uint() const noexcept -> std::uint32_t {
        return (std::uint32_t{m_bytes[0]} << 24U) | (std::uint32_t{m_bytes[1]} << 16U) |
            (std::uint32_t{m_bytes[2]} << 8U) | std::uint32_t{m_bytes[3]};
    }

    /// Dotted decimal without leading zeros, such as "192.0.2.1"; at most 15 bytes.
    [[nodiscard]] auto to_string() const -> std::string {
        std::string out;
        out.reserve(15);
        for (std::size_t i = 0; i < m_bytes.size(); ++i) {
            if (i > 0) {
                out.push_back('.');
            }
            append_decimal(out, m_bytes[i]);
        }
        return out;
    }

    friend constexpr auto operator==(const ipv4_address& a, const ipv4_address& b) noexcept -> bool = default;
    /// Byte by byte, which is the order of the numbers.
    friend constexpr auto operator<=>(const ipv4_address& a, const ipv4_address& b) noexcept
        -> std::strong_ordering = default;

private:
    /// Appends the decimal digits of `value`, without leading zeros.
    static auto append_decimal(std::string& out, std::uint8_t value) -> void {
        if (value >= 100) {
            out.push_back(static_cast<char>('0' + (value / 100)));
        }
        if (value >= 10) {
            out.push_back(static_cast<char>('0' + ((value / 10) % 10)));
        }
        out.push_back(static_cast<char>('0' + (value % 10)));
    }

    std::array<std::uint8_t, 4> m_bytes{};
};

/// An IPv6 address: 16 bytes in network byte order.
class ipv6_address {
public:
    /// The address "::".
    constexpr ipv6_address() noexcept = default;

    /// From 16 bytes in network byte order.
    constexpr explicit ipv6_address(const std::array<std::uint8_t, 16>& octets) noexcept : m_bytes{octets} {}

    [[nodiscard]] constexpr auto bytes() const noexcept -> std::array<std::uint8_t, 16> { return m_bytes; }

    /// The RFC 5952 text, without brackets: leading zeros dropped, the longest run of two or more zero groups (the
    /// first of equal runs) written "::", lowercase hexadecimal; an IPv4-mapped address (::ffff:0:0/96) ends in
    /// dotted decimal, as "::ffff:192.0.2.1".
    [[nodiscard]] auto to_string() const -> std::string {
        std::string out;
        out.reserve(39);
        if (is_ipv4_mapped()) {
            out.append("::ffff:");
            // At most 15 bytes, which fit the small-string buffer of every standard library: no allocation.
            out.append(ipv4_address{std::array<std::uint8_t, 4>{m_bytes[12], m_bytes[13], m_bytes[14], m_bytes[15]}}
                    .to_string());
            return out;
        }
        std::array<unsigned int, 8> groups{};
        for (std::size_t i = 0; i < groups.size(); ++i) {
            groups[i] = (static_cast<unsigned int>(m_bytes[2 * i]) << 8U) | m_bytes[(2 * i) + 1];
        }
        // The longest run of zero groups, the first of equal ones; a single zero group is not compressed.
        std::size_t best_start = groups.size();
        std::size_t best_length = 1;
        for (std::size_t i = 0; i < groups.size();) {
            if (groups[i] != 0) {
                ++i;
                continue;
            }
            std::size_t end = i;
            while (end < groups.size() && groups[end] == 0) {
                ++end;
            }
            if (end - i > best_length) {
                best_start = i;
                best_length = end - i;
            }
            i = end;
        }
        bool colon_needed = false;
        for (std::size_t i = 0; i < groups.size();) {
            if (i == best_start) {
                out.append("::");
                colon_needed = false;
                i += best_length;
                continue;
            }
            if (colon_needed) {
                out.push_back(':');
            }
            append_hex_group(out, groups[i]);
            colon_needed = true;
            ++i;
        }
        return out;
    }

    friend constexpr auto operator==(const ipv6_address& a, const ipv6_address& b) noexcept -> bool = default;
    friend constexpr auto operator<=>(const ipv6_address& a, const ipv6_address& b) noexcept
        -> std::strong_ordering = default;

private:
    [[nodiscard]] constexpr auto is_ipv4_mapped() const noexcept -> bool {
        for (std::size_t i = 0; i < 10; ++i) {
            if (m_bytes[i] != 0) {
                return false;
            }
        }
        return m_bytes[10] == 0xFF && m_bytes[11] == 0xFF;
    }

    /// Appends a 16-bit group in lowercase hexadecimal without leading zeros.
    static auto append_hex_group(std::string& out, unsigned int group) -> void {
        constexpr std::string_view digits = "0123456789abcdef";
        bool started = false;
        for (unsigned int shift = 12;; shift -= 4) {
            const unsigned int digit = (group >> shift) & 0xFU;
            if (digit != 0 || started || shift == 0) {
                out.push_back(digits[digit]);
                started = true;
            }
            if (shift == 0) {
                break;
            }
        }
    }

    std::array<std::uint8_t, 16> m_bytes{};
};

} // namespace uripp
