#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <string>
#include <string_view>

namespace uripp::detail {

/// Whether the '%' at `pos` starts a valid percent-encoding: two hexadecimal digits follow it.
/// Precondition: pos < text.size().
constexpr auto is_percent_encoding(std::string_view text, std::size_t pos) noexcept -> bool {
    return text.size() - pos >= 3 && hex_value(text[pos + 1]) >= 0 && hex_value(text[pos + 2]) >= 0;
}

/// The byte encoded by the two hexadecimal digits after the '%' at `pos`.
/// Precondition: is_percent_encoding(text, pos).
constexpr auto percent_decoded_byte(std::string_view text, std::size_t pos) noexcept -> char {
    return static_cast<char>((hex_value(text[pos + 1]) * 16) + hex_value(text[pos + 2]));
}

/// Skips, from `pos` rightwards, the bytes in `allowed` and the valid "%XX", and returns the position of the first
/// byte it cannot skip, which may be the length of the text. A '%' always starts a percent-encoding, even when
/// `allowed` contains '%'; one not followed by two hexadecimal digits is invalid_percent_encoding.
constexpr auto skip_allowed(std::string_view text, std::size_t pos, const charset& allowed) noexcept
    -> result<std::size_t> {
    // Parsing runs this on almost every byte, in constant evaluation too, where each statement and each call counts
    // against the compiler's step limit: so a tight loop over a raw pointer, one call per byte.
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

/// One byte of decoded text.
struct decoded_byte {
    char value{};
    /// The position of the next byte of the encoded text.
    std::size_t next{};
    bool from_percent{};
};

/// Decodes the byte at `pos`: a valid "%XX" gives one byte, a '+' gives a space when `plus_as_space`, and any other
/// byte, an invalid '%' included, gives itself. It never reads past the text.
/// Precondition: pos < text.size().
constexpr auto decode_at(std::string_view text, std::size_t pos, bool plus_as_space) noexcept -> decoded_byte {
    assert(pos < text.size());
    if (pos >= text.size()) {
        return {.value = '\0', .next = text.size(), .from_percent = false};
    }
    const char c = text[pos];
    if (c == '%' && is_percent_encoding(text, pos)) {
        return {.value = percent_decoded_byte(text, pos), .next = pos + 3, .from_percent = true};
    }
    if (plus_as_space && c == '+') {
        return {.value = ' ', .next = pos + 1, .from_percent = false};
    }
    return {.value = c, .next = pos + 1, .from_percent = false};
}

/// Whether a byte that a "%XX" of a host name decodes to makes the decoded name fail (HOST-6): a control byte, a
/// space, DEL, or one of "/\?#@:[]%", any of which could change what the name means.
constexpr auto is_forbidden_in_decoded_host(char c) noexcept -> bool {
    const auto b = static_cast<unsigned char>(c);
    return b <= 0x20 || b == 0x7F || std::string_view{"/\\?#@:[]%"}.contains(c);
}

/// The decoded form of validated text, text in which every '%' starts a valid "%XX". It allocates once.
inline auto decode_valid(std::string_view text, bool plus_as_space) -> std::string {
    std::size_t length = 0;
    for (std::size_t pos = 0; pos < text.size(); ++length) {
        pos = decode_at(text, pos, false).next;
    }
    std::string out(length, '\0');
    std::size_t written = 0;
    for (std::size_t pos = 0; pos < text.size();) {
        const decoded_byte decoded = decode_at(text, pos, plus_as_space);
        out[written++] = decoded.value;
        pos = decoded.next;
    }
    return out;
}

/// Whether the decoded form of validated text equals `bytes`: '+' is a space when `plus_as_space`, and ASCII letter
/// case is ignored on both sides when `ignore_case`. It decodes byte by byte and never allocates. The keys of query
/// parameters are compared by it, with the rules of their params_view.
constexpr auto decoded_equals(
    std::string_view text, std::string_view bytes, bool plus_as_space, bool ignore_case) noexcept -> bool {
    std::size_t pos = 0;
    std::size_t k = 0;
    while (pos < text.size()) {
        if (k == bytes.size()) {
            return false;
        }
        const decoded_byte decoded = decode_at(text, pos, plus_as_space);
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

/// Whether two validated texts decode to the same bytes, under the rules of decoded_equals. When `b` decodes to some
/// bytes under them, this holds exactly when decoded_equals(a, those bytes, ...) does.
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

/// Appends validated text to `out`. A "%XX" that encodes an unreserved byte is written as that byte when
/// `decode_unreserved`; any other "%XX" gets uppercase hexadecimal digits when `uppercase_hex`; every other byte is
/// copied. Decoding unreserved bytes never yields a delimiter, so component boundaries do not move.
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
        const char decoded = percent_decoded_byte(text, pos);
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

/// How encode() writes one byte.
enum class byte_encoding : std::uint8_t {
    plus, ///< As '+': a space when space_as_plus.
    literal, ///< As itself.
    percent, ///< As '%' and two uppercase hexadecimal digits.
};

/// The rules of encode(), in order: the first that applies decides. `space_as_plus` is that of encode_options.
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

/// The length of the encoded form of `bytes`: one byte for each byte written as itself or as '+', three for each
/// written as "%XX". When the length does not fit std::size_t, the largest std::size_t, which no string can hold.
constexpr auto encoded_length(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> std::size_t {
    std::size_t percent = 0;
    for (const char c : bytes) {
        if (encoding_of(c, allowed, space_as_plus) == byte_encoding::percent) {
            ++percent;
        }
    }
    // Each "%XX" adds two bytes to the one it encodes; `percent` is at most the size, so the subtraction is safe.
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    const std::size_t size = bytes.size();
    if (percent > (largest - size) / 2) {
        return largest;
    }
    return size + (2 * percent);
}

/// Writes the encoded form of `bytes` at `out`, by the rules of encoding_of, and returns the end of what it wrote.
/// Precondition: `out` has encoded_length(bytes, allowed, space_as_plus) writable bytes that do not overlap `bytes`.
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
            *out++ = hex_upper(b & 0xFU);
            break;
        }
        }
    }
    return out;
}

} // namespace uripp::detail
