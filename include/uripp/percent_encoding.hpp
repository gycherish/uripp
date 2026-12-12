#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace uripp {

/// Percent-encodes every byte of `bytes` that is not in `allowed`, with uppercase hexadecimal digits. '%' is always
/// encoded, and an existing "%XX" is not recognized: "%41" becomes "%2541". It never fails, and allocates once; it
/// does not check max_length, which bounds a URI value, not an encoded component.
auto encode(std::string_view bytes, const charset& allowed, encode_options options = {}) -> std::string;

/// Writes what the encode above returns into the first n bytes of `out`, and returns n. Fails with no_space, writing
/// nothing, when `out` is shorter than encoded_size(bytes, allowed, options); the rest of `out` is never written.
/// Precondition: `out` does not overlap `bytes`.
constexpr auto encode(std::span<char> out, std::string_view bytes, const charset& allowed,
    encode_options options = {}) noexcept -> result<std::size_t>;

/// The length of the result of encode; the largest std::size_t when it does not fit one, which no buffer and no
/// std::string can hold.
constexpr auto encoded_size(std::string_view bytes, const charset& allowed, encode_options options = {}) noexcept
    -> std::size_t {
    return detail::encoded_length(bytes, allowed, options.space_as_plus);
}

/// Decodes each "%XX" to one byte, only once: a decoded '%' is never decoded again; other bytes stay as they are,
/// except '+' with plus_as_space. Fails with invalid_percent_encoding when a '%' is not followed by two hexadecimal
/// digits. It allocates once.
///
/// Write decode(text) for the default options, and decode_options{...} or designated initializers otherwise:
/// decode(text, {}) is ambiguous with the buffer overload when `text` is a non-const std::string or char array.
auto decode(std::string_view text, decode_options options = {}) -> result<std::string>;

/// Writes what the decode above returns into the first n bytes of `out`, and returns n. Fails with
/// invalid_percent_encoding as that decode does, and otherwise with no_space when `out` is shorter than the result;
/// on failure `out` is unchanged, and the rest of `out` is never written. A buffer as long as `text` always suffices.
/// `out` may start at text.data(), to decode in place.
/// Precondition: `out` starts at text.data() or does not overlap `text`.
///
/// Write decode(out, text) for the default options, and decode_options{...} or designated initializers otherwise:
/// in decode(x, {}), {} could be the options of the decode above or an empty text for this one. When `x` is a
/// non-const std::array or std::vector of char, which the decode above does not take, decode(x, {}) compiles and
/// decodes the empty text into `x`.
constexpr auto decode(std::span<char> out, std::string_view text, decode_options options = {}) noexcept
    -> result<std::size_t>;

/// The length of the result of decode, at most text.size(); '+' does not change it, so it takes no options. Fails
/// with invalid_percent_encoding when a '%' is not followed by two hexadecimal digits.
constexpr auto decoded_size(std::string_view text) noexcept -> result<std::size_t>;

/// Checks that `text` holds only bytes of `allowed` and valid "%XX". The first offending byte from the left decides
/// the error: invalid_percent_encoding for a '%' not followed by two hexadecimal digits, invalid_character for a byte
/// that is neither in `allowed` nor a '%'.
constexpr auto validate(std::string_view text, const charset& allowed) noexcept -> result<void>;

/// Whether `text`, decoded as decode does, equals `bytes`, without decoding it into memory. False when a '%' of
/// `text` is not followed by two hexadecimal digits, as such text has no decoded form. The bytes of `bytes`, '%' and
/// '+' included, are compared as they are.
constexpr auto decoded_equals(std::string_view text, std::string_view bytes, decode_options options = {}) noexcept
    -> bool {
    return detail::decoded_equals(text, bytes, options.plus_as_space, false);
}

/// As decoded_equals, but ASCII letters compare equal in either case, on both sides; other bytes compare as they are.
constexpr auto decoded_iequals(std::string_view text, std::string_view bytes, decode_options options = {}) noexcept
    -> bool {
    return detail::decoded_equals(text, bytes, options.plus_as_space, true);
}

} // namespace uripp

#include "uripp/impl/percent_encoding.ipp"
