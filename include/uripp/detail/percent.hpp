#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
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
constexpr auto percent_value(std::string_view text, std::size_t pos) noexcept -> char {
    return static_cast<char>((hex_value(text[pos + 1]) * 16) + hex_value(text[pos + 2]));
}

/// Skips, from `pos` rightwards, the bytes in `allowed` and the valid "%XX", and returns the position of the first
/// byte it cannot skip, which may be the length of the text. A '%' always starts a percent-encoding, even when
/// `allowed` contains '%'; one not followed by two hexadecimal digits is invalid_percent_encoding.
constexpr auto skip_allowed(std::string_view text, std::size_t pos, const charset& allowed) noexcept
    -> result<std::size_t>;

struct decoded_byte {
    char value{};
    /// The position of the next byte of the encoded text.
    std::size_t next{};
    bool from_percent{};
};

/// Decodes the byte at `pos`: a valid "%XX" gives one byte, a '+' gives a space when `plus_as_space`, and any other
/// byte, an invalid '%' included, gives itself. It never reads past the text. Every decoding steps with it: each step
/// takes 1 or 3 bytes and gives 1, and `next` does not depend on `plus_as_space`.
/// Precondition: pos < text.size().
constexpr auto decode_at(std::string_view text, std::size_t pos, bool plus_as_space) noexcept -> decoded_byte;

/// Whether a step of decode_at took a '%' not followed by two hexadecimal digits: the only step that gives '%' without
/// decoding a "%XX".
constexpr auto is_invalid_percent(const decoded_byte& step) noexcept -> bool {
    return !step.from_percent && step.value == '%';
}

/// Whether `c`, decoded from a "%XX" of a host name, could change what the name means.
constexpr auto is_forbidden_in_decoded_host(char c) noexcept -> bool {
    const auto b = static_cast<unsigned char>(c);
    return b <= 0x20 || b == 0x7F || std::string_view{"/\\?#@:[]%"}.contains(c);
}

struct decoded_measure {
    /// The length of the decoded form: one byte per step of decode_at, an invalid '%' included.
    std::size_t length{};
    /// No step took an invalid '%'.
    bool valid{};
};

/// Steps through the whole text with decode_at, without stopping at an invalid '%', so `length` counts every step that
/// decode_into takes. It is defined for any text.
constexpr auto measure_decoded(std::string_view text) noexcept -> decoded_measure;

/// Writes the decoded form of `text` at `out`, one byte per step of decode_at, and returns the end of what it wrote:
/// `out` + measure_decoded(text).length, also when the text has an invalid '%', which it writes as itself. It may
/// decode in place: each step reads its bytes before it writes at or left of the first of them.
/// Precondition: `out` has measure_decoded(text).length writable bytes, which start at text.data() or do not overlap
/// `text`.
constexpr auto decode_into(char* out, std::string_view text, bool plus_as_space) noexcept -> char*;

/// Whether `buffer` and `text` share a byte. Only for run-time checks: std::less orders pointers into different
/// objects, which constant evaluation cannot do.
inline auto buffer_overlaps(std::span<const char> buffer, std::string_view text) noexcept -> bool {
    const std::less<> less;
    return !buffer.empty() && !text.empty() && less(buffer.data(), text.data() + text.size()) &&
        less(text.data(), buffer.data() + buffer.size());
}

/// The decoded form of validated text, text in which every '%' starts a valid "%XX". It allocates once.
/// Precondition (checked by assert): measure_decoded(text).valid.
auto decode_valid(std::string_view text, bool plus_as_space) -> std::string;

/// Whether the decoded form of `text` equals `bytes`: '+' is a space when `plus_as_space`, and ASCII letter case is
/// ignored on both sides when `ignore_case`. False when the text has an invalid '%', so it takes any text, validated
/// or not. It decodes byte by byte and never allocates.
constexpr auto decoded_equals(
    std::string_view text, std::string_view bytes, bool plus_as_space, bool ignore_case) noexcept -> bool;

/// Whether two validated texts decode to the same bytes, under the rules of decoded_equals. When `b` decodes to some
/// bytes under them, this holds exactly when decoded_equals(a, those bytes, ...) does.
constexpr auto decoded_texts_equal(
    std::string_view a, std::string_view b, bool plus_as_space, bool ignore_case) noexcept -> bool;

/// Calls visit(c, encoded) on each byte of `text` with its percent-encodings normalized, in order. A "%XX" that encodes
/// an unreserved byte gives that byte when `decode_unreserved`; any other "%XX" gives its three bytes, with uppercase
/// hexadecimal digits when `uppercase_hex`, and `encoded` true; every other byte, a '%' that starts no "%XX" included,
/// gives itself. Decoding unreserved bytes never yields a delimiter, so component boundaries do not move. `visit` must
/// not throw.
template <class Visit>
constexpr auto for_each_percent_normalized(
    std::string_view text, bool decode_unreserved, bool uppercase_hex, const Visit& visit) noexcept -> void;

/// How encode() writes one byte.
enum class byte_encoding : std::uint8_t {
    plus, ///< As '+': a space when space_as_plus.
    literal,
    percent, ///< As '%' and two uppercase hexadecimal digits.
};

/// The rules of encode(), in order: the first that applies decides.
constexpr auto encoding_of(char c, const charset& allowed, bool space_as_plus) noexcept -> byte_encoding;

/// The length of `size` bytes of which `percent` are written as "%XX"; the largest std::size_t when it does not fit
/// one.
constexpr auto saturating_encoded_length(std::size_t size, std::size_t percent) noexcept -> std::size_t;

/// The largest std::size_t when the length does not fit one.
constexpr auto encoded_length(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> std::size_t;

/// Writes the encoded form of `bytes` at `out`, by the rules of encoding_of, and returns the end of what it wrote:
/// `out` + encoded_length(bytes, allowed, space_as_plus) when that does not saturate.
/// Precondition: `out` has encoded_length(bytes, allowed, space_as_plus) writable bytes that do not overlap `bytes`.
constexpr auto encode_into(char* out, std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> char*;

} // namespace uripp::detail

#include "uripp/detail/impl/percent.ipp"
