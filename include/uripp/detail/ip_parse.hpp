#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

namespace uripp::detail {

/// The outcome of scanning one RFC 3986 dec-octet.
struct dec_octet_scan {
    /// After the octet; 0 on failure.
    std::size_t pos{};
    std::uint8_t value{};
    bool ok{};
};

/// Scans a dec-octet at `pos`: 1 to 3 decimal digits, no leading zero, at most 255. It stops before the first byte
/// that is not a digit.
constexpr auto scan_dec_octet(std::string_view text, std::size_t pos) noexcept -> dec_octet_scan {
    if (pos >= text.size() || !digit_chars.contains(text[pos])) {
        return {};
    }
    const std::size_t start = pos;
    int value = text[pos] - '0';
    ++pos;
    while (pos < text.size() && digit_chars.contains(text[pos])) {
        const int next = (value * 10) + (text[pos] - '0');
        if (text[start] == '0' || next > 255) {
            return {};
        }
        value = next;
        ++pos;
    }
    return {.pos = pos, .value = static_cast<std::uint8_t>(value), .ok = true};
}

/// The address when the whole text is an RFC 3986 IPv4address: four dec-octets separated by '.'. Otherwise nothing,
/// since such a host is a host name rather than an error; it stops at the first byte that does not fit.
constexpr auto parse_ipv4(std::string_view text) noexcept -> std::optional<ipv4_address> {
    std::array<std::uint8_t, 4> octets{};
    std::size_t pos = 0;
    for (std::size_t i = 0; i < octets.size(); ++i) {
        if (i > 0) {
            if (pos >= text.size() || text[pos] != '.') {
                return std::nullopt;
            }
            ++pos;
        }
        const dec_octet_scan octet = scan_dec_octet(text, pos);
        if (!octet.ok) {
            return std::nullopt;
        }
        octets[i] = octet.value;
        pos = octet.pos;
    }
    if (pos != text.size()) {
        return std::nullopt;
    }
    return ipv4_address{octets};
}

/// The address when the whole text is an RFC 3986 IPv6address; otherwise invalid_ip_literal. It reads left to right in
/// one pass and never allocates.
constexpr auto parse_ipv6(std::string_view text) noexcept -> result<ipv6_address> {
    constexpr std::size_t no_gap = 8;
    constexpr std::unexpected<error> failure{error::invalid_ip_literal};
    const std::size_t n = text.size();
    std::array<unsigned int, 8> groups{};
    std::size_t count = 0; // Groups read; an embedded IPv4 address counts as two.
    std::size_t gap = no_gap; // The number of groups before "::".
    std::size_t i = 0;
    const auto assemble = [&groups, &count, &gap]() -> ipv6_address {
        std::array<std::uint8_t, 16> octets{};
        const std::size_t before = gap == no_gap ? count : gap;
        for (std::size_t k = 0; k < count; ++k) {
            const std::size_t slot = k < before ? k : 8 - (count - k);
            octets[2 * slot] = static_cast<std::uint8_t>(groups[k] >> 8U);
            octets[(2 * slot) + 1] = static_cast<std::uint8_t>(groups[k]);
        }
        return ipv6_address{octets};
    };

    if (n > 0 && text[0] == ':') {
        if (n < 2 || text[1] != ':') {
            return failure;
        }
        gap = 0;
        i = 2;
        if (i == n) {
            return assemble();
        }
    }
    while (true) {
        // A group of 1 to 4 hexadecimal digits.
        std::size_t j = i;
        unsigned int value = 0;
        while (j < n && j - i < 4 && hex_value(text[j]) >= 0) {
            value = (value * 16U) + static_cast<unsigned int>(hex_value(text[j]));
            ++j;
        }
        if (j == i) {
            return failure;
        }
        if (j < n && text[j] == '.') {
            // The digits just read start an embedded IPv4 address: the last 32 bits, to the end of the text, after
            // exactly 6 groups, or at most 5 with "::".
            const std::optional<ipv4_address> ipv4 = parse_ipv4(std::string_view{text.data() + i, n - i});
            if (!ipv4 || (gap == no_gap ? count != 6 : count > 5)) {
                return failure;
            }
            const std::array<std::uint8_t, 4> octets = ipv4->bytes();
            groups[count++] = (static_cast<unsigned int>(octets[0]) << 8U) | octets[1];
            groups[count++] = (static_cast<unsigned int>(octets[2]) << 8U) | octets[3];
            return assemble();
        }
        groups[count++] = value;
        i = j;

        // After a group: the end, "::" or ':'. Without "::" there are exactly 8 groups; "::" stands for at least one
        // zero group, so with it there are at most 7.
        if (i == n) {
            if (gap == no_gap ? count == 8 : count <= 7) {
                return assemble();
            }
            return failure;
        }
        if (text[i] != ':') {
            return failure;
        }
        if (i + 1 < n && text[i + 1] == ':') {
            if (gap != no_gap || count == 8) {
                return failure;
            }
            gap = count;
            i += 2;
            if (i == n) {
                return assemble();
            }
            if (count == 7) {
                // After 7 groups, "::" can only end the text.
                return failure;
            }
        } else {
            if (gap == no_gap ? count == 8 : count >= 7) {
                return failure;
            }
            ++i;
        }
    }
}

/// The parts when the whole text is an RFC 3986 IPvFuture; the leading 'v' may be either case. Otherwise
/// invalid_ip_literal.
constexpr auto parse_ipvfuture(std::string_view text) noexcept -> result<ipvfuture> {
    // An IPvFuture can be most of a long URI literal parsed in constant evaluation, where each statement and each
    // call counts against the compiler's step limit: so tight loops over a raw pointer, one call per byte.
    const char* const p = text.data();
    const std::size_t n = text.size();
    if (n == 0 || (p[0] != 'v' && p[0] != 'V')) {
        return std::unexpected{error::invalid_ip_literal};
    }
    std::size_t pos = 1;
    while (pos < n && hexdig_chars.contains(p[pos])) {
        ++pos;
    }
    if (pos == 1 || pos == n || p[pos] != '.') {
        return std::unexpected{error::invalid_ip_literal};
    }
    const std::size_t dot = pos;
    ++pos;
    while (pos < n && ipvfuture_chars.contains(p[pos])) {
        ++pos;
    }
    if (pos == dot + 1 || pos < n) {
        return std::unexpected{error::invalid_ip_literal};
    }
    return ipvfuture{
        .version = std::string_view{text.data() + 1, dot - 1},
        .address = std::string_view{text.data() + dot + 1, n - dot - 1},
    };
}

} // namespace uripp::detail
