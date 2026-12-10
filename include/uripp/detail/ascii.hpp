#pragma once

#include <cstddef>
#include <string_view>

namespace uripp::detail {

/// Any byte other than an ASCII uppercase letter stays as it is.
constexpr auto ascii_to_lower(char c) noexcept -> char {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

/// Any byte other than an ASCII lowercase letter stays as it is.
constexpr auto ascii_to_upper(char c) noexcept -> char {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

constexpr auto ascii_iequals(std::string_view a, std::string_view b) noexcept -> bool {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (ascii_to_lower(a[i]) != ascii_to_lower(b[i])) {
            return false;
        }
    }
    return true;
}

/// The value 0 to 15 of a hexadecimal digit, or -1 when `c` is not one.
constexpr auto hex_value(char c) noexcept -> int {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

inline constexpr std::string_view upper_hex_digits = "0123456789ABCDEF";

/// The uppercase hexadecimal digit of a value 0 to 15.
constexpr auto hex_upper(unsigned int value) noexcept -> char { return upper_hex_digits[value & 0xFU]; }

} // namespace uripp::detail
