#pragma once

#include "uripp/detail/ip_format.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace uripp::detail {

constexpr auto is_v4_mapped(const std::array<std::uint8_t, 16>& octets) noexcept -> bool {
    for (std::size_t i = 0; i < 10; ++i) {
        if (octets[i] != 0) {
            return false;
        }
    }
    return octets[10] == 0xFF && octets[11] == 0xFF;
}

constexpr auto write_ipv4(const std::array<std::uint8_t, 4>& octets, char* out) noexcept -> char* {
    for (std::size_t i = 0; i < octets.size(); ++i) {
        if (i > 0) {
            *out++ = '.';
        }
        const unsigned int value = octets[i];
        if (value >= 100) {
            *out++ = static_cast<char>('0' + (value / 100));
        }
        if (value >= 10) {
            *out++ = static_cast<char>('0' + ((value / 10) % 10));
        }
        *out++ = static_cast<char>('0' + (value % 10));
    }
    return out;
}

constexpr auto write_hex_group(unsigned int group, char* out) noexcept -> char* {
    bool started = false;
    for (unsigned int shift = 12;; shift -= 4) {
        const unsigned int digit = (group >> shift) & 0xFU;
        if (digit != 0 || started || shift == 0) {
            *out++ = hex_lower(digit);
            started = true;
        }
        if (shift == 0) {
            return out;
        }
    }
}

constexpr auto write_ipv6(const std::array<std::uint8_t, 16>& octets, char* out) noexcept -> char* {
    if (is_v4_mapped(octets)) {
        for (const char c : std::string_view{"::ffff:"}) {
            *out++ = c;
        }
        return write_ipv4(std::array<std::uint8_t, 4>{octets[12], octets[13], octets[14], octets[15]}, out);
    }
    std::array<unsigned int, 8> groups{};
    for (std::size_t i = 0; i < groups.size(); ++i) {
        groups[i] = (static_cast<unsigned int>(octets[2 * i]) << 8U) | octets[(2 * i) + 1];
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
            *out++ = ':';
            *out++ = ':';
            colon_needed = false;
            i += best_length;
            continue;
        }
        if (colon_needed) {
            *out++ = ':';
        }
        out = write_hex_group(groups[i], out);
        colon_needed = true;
        ++i;
    }
    return out;
}

} // namespace uripp::detail
