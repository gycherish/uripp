#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"

#include <cstddef>
#include <cstdint>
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
/// byte, an invalid '%' included, gives itself. It never reads past the text.
/// Precondition: pos < text.size().
constexpr auto decode_at(std::string_view text, std::size_t pos, bool plus_as_space) noexcept -> decoded_byte;

/// Whether `c`, decoded from a "%XX" of a host name, could change what the name means.
constexpr auto is_forbidden_in_decoded_host(char c) noexcept -> bool {
    const auto b = static_cast<unsigned char>(c);
    return b <= 0x20 || b == 0x7F || std::string_view{"/\\?#@:[]%"}.contains(c);
}

/// The decoded form of validated text, text in which every '%' starts a valid "%XX". It allocates once.
auto decode_valid(std::string_view text, bool plus_as_space) -> std::string;

/// Whether the decoded form of validated text equals `bytes`: '+' is a space when `plus_as_space`, and ASCII letter
/// case is ignored on both sides when `ignore_case`. It decodes byte by byte and never allocates.
constexpr auto decoded_equals(
    std::string_view text, std::string_view bytes, bool plus_as_space, bool ignore_case) noexcept -> bool;

/// Whether two validated texts decode to the same bytes, under the rules of decoded_equals. When `b` decodes to some
/// bytes under them, this holds exactly when decoded_equals(a, those bytes, ...) does.
constexpr auto decoded_texts_equal(
    std::string_view a, std::string_view b, bool plus_as_space, bool ignore_case) noexcept -> bool;

/// Appends validated text to `out`. A "%XX" that encodes an unreserved byte is written as that byte when
/// `decode_unreserved`; any other "%XX" gets uppercase hexadecimal digits when `uppercase_hex`; every other byte is
/// copied. Decoding unreserved bytes never yields a delimiter, so component boundaries do not move.
auto append_percent_normalized(std::string& out, std::string_view text, bool decode_unreserved, bool uppercase_hex)
    -> void;

/// How encode() writes one byte.
enum class byte_encoding : std::uint8_t {
    plus, ///< As '+': a space when space_as_plus.
    literal,
    percent, ///< As '%' and two uppercase hexadecimal digits.
};

/// The rules of encode(), in order: the first that applies decides.
constexpr auto encoding_of(char c, const charset& allowed, bool space_as_plus) noexcept -> byte_encoding;

/// The largest std::size_t when the length does not fit one.
constexpr auto encoded_length(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> std::size_t;

/// Writes the encoded form of `bytes` at `out`, by the rules of encoding_of, and returns the end of what it wrote.
/// Precondition: `out` has encoded_length(bytes, allowed, space_as_plus) writable bytes that do not overlap `bytes`.
constexpr auto encode_into(char* out, std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept
    -> char*;

} // namespace uripp::detail

#include "uripp/detail/impl/percent.ipp"
