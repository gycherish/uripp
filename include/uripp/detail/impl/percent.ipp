#pragma once

#include "uripp/detail/percent.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <limits>
#include <string>
#include <string_view>

namespace uripp::detail {

constexpr auto skip_allowed(std::string_view text, std::size_t pos, const charset& allowed) noexcept
    -> result<std::size_t> {
    // A tight loop over a raw pointer keeps constant evaluation within the step limit.
    const char* const p = text.data();
    const std::size_t n = text.size();
    while (true) {
        while (pos < n && p[pos] != '%' && allowed.contains(p[pos])) {
            ++pos;
        }
        if (pos >= n || p[pos] != '%') {
            return pos;
        }
        if (n - pos < 3 || !hexdig_chars.contains(p[pos + 1]) || !hexdig_chars.contains(p[pos + 2])) {
            return std::unexpected{error::invalid_percent_encoding};
        }
        pos += 3;
    }
}

constexpr auto decode_at(std::string_view text, std::size_t pos, bool plus_as_space) noexcept -> decoded_byte {
    assert(pos < text.size());
    if (pos >= text.size()) {
        return {.value = '\0', .next = text.size(), .from_percent = false};
    }
    const char c = text[pos];
    if (c == '%' && is_percent_encoding(text, pos)) {
        return {.value = percent_value(text, pos), .next = pos + 3, .from_percent = true};
    }
    if (plus_as_space && c == '+') {
        return {.value = ' ', .next = pos + 1, .from_percent = false};
    }
    return {.value = c, .next = pos + 1, .from_percent = false};
}

constexpr auto measure_decoded(std::string_view text) noexcept -> decoded_measure {
    decoded_measure measure{.length = 0, .valid = true};
    for (std::size_t pos = 0; pos < text.size(); ++measure.length) {
        const decoded_byte step = decode_at(text, pos, false);
        if (is_invalid_percent(step)) {
            measure.valid = false;
        }
        pos = step.next;
    }
    return measure;
}

constexpr auto decode_into(char* out, std::string_view text, bool plus_as_space) noexcept -> char* {
    for (std::size_t pos = 0; pos < text.size();) {
        const decoded_byte step = decode_at(text, pos, plus_as_space);
        *out++ = step.value;
        pos = step.next;
    }
    return out;
}

inline auto decode_valid(std::string_view text, bool plus_as_space) -> std::string {
    const decoded_measure measure = measure_decoded(text);
    assert(measure.valid);
    std::string out(measure.length, '\0');
    [[maybe_unused]] const char* const end = decode_into(out.data(), text, plus_as_space);
    assert(end == out.data() + out.size());
    return out;
}

constexpr auto decoded_equals(
    std::string_view text, std::string_view bytes, bool plus_as_space, bool ignore_case) noexcept -> bool {
    std::size_t pos = 0;
    std::size_t k = 0;
    while (pos < text.size()) {
        if (k == bytes.size()) {
            return false;
        }
        const decoded_byte decoded = decode_at(text, pos, plus_as_space);
        if (is_invalid_percent(decoded)) {
            return false;
        }
        char a = decoded.value;
        char b = bytes[k];
        if (ignore_case) {
            a = ascii_to_lower(a);
            b = ascii_to_lower(b);
        }
        if (a != b) {
            return false;
        }
        pos = decoded.next;
        ++k;
    }
    return k == bytes.size();
}

constexpr auto decoded_texts_equal(
    std::string_view a, std::string_view b, bool plus_as_space, bool ignore_case) noexcept -> bool {
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < a.size() && j < b.size()) {
        const decoded_byte x = decode_at(a, i, plus_as_space);
        const decoded_byte y = decode_at(b, j, plus_as_space);
        if (ignore_case ? ascii_to_lower(x.value) != ascii_to_lower(y.value) : x.value != y.value) {
            return false;
        }
        i = x.next;
        j = y.next;
    }
    return i == a.size() && j == b.size();
}

inline auto append_percent_normalized(
    std::string& out, std::string_view text, bool decode_unreserved, bool uppercase_hex) -> void {
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t percent = text.find('%', pos);
        const std::size_t run_end = percent == std::string_view::npos ? text.size() : percent;
        out.append(text.data() + pos, run_end - pos);
        pos = run_end;
        if (pos == text.size()) {
            break;
        }
        if (!is_percent_encoding(text, pos)) {
            out.push_back('%');
            ++pos;
            continue;
        }
        const char decoded = percent_value(text, pos);
        if (decode_unreserved && unreserved_chars.contains(decoded)) {
            out.push_back(decoded);
        } else if (uppercase_hex) {
            out.push_back('%');
            out.push_back(ascii_to_upper(text[pos + 1]));
            out.push_back(ascii_to_upper(text[pos + 2]));
        } else {
            out.append(text.data() + pos, 3);
        }
        pos += 3;
    }
}

constexpr auto encoding_of(char c, const charset& allowed, bool space_as_plus) noexcept -> byte_encoding {
    if (space_as_plus && c == ' ') {
        return byte_encoding::plus;
    }
    if (space_as_plus && c == '+') {
        return byte_encoding::percent;
    }
    if (c == '%' || !allowed.contains(c)) {
        return byte_encoding::percent;
    }
    return byte_encoding::literal;
}

constexpr auto saturating_encoded_length(std::size_t size, std::size_t percent) noexcept -> std::size_t {
    // Each "%XX" adds two bytes to the one it encodes.
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    if (percent > (largest - size) / 2) {
        return largest;
    }
    return size + (2 * percent);
}

constexpr auto encoded_length(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> std::size_t {
    std::size_t percent = 0;
    for (const char c : bytes) {
        if (encoding_of(c, allowed, space_as_plus) == byte_encoding::percent) {
            ++percent;
        }
    }
    return saturating_encoded_length(bytes.size(), percent);
}

constexpr auto encode_into(char* out, std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> char* {
    for (const char c : bytes) {
        switch (encoding_of(c, allowed, space_as_plus)) {
        case byte_encoding::plus:
            *out++ = '+';
            break;
        case byte_encoding::literal:
            *out++ = c;
            break;
        case byte_encoding::percent: {
            const unsigned int b = static_cast<unsigned char>(c);
            *out++ = '%';
            *out++ = hex_upper(b >> 4U);
            *out++ = hex_upper(b);
            break;
        }
        }
    }
    return out;
}

} // namespace uripp::detail
