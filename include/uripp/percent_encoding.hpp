#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <string>
#include <string_view>

namespace uripp {

/// Percent-encodes every byte of `bytes` that is not in `allowed`, with uppercase hexadecimal digits. '%' is always
/// encoded, and an existing "%XX" is not recognized: "%41" becomes "%2541". It never fails, and allocates once; it
/// does not check max_length, which bounds a URI value, not an encoded component.
auto encode(std::string_view bytes, const charset& allowed, encode_options options = {}) -> std::string;

/// Decodes each "%XX" to one byte in a single pass, so a decoded '%' is never decoded again; other bytes stay as they
/// are, except '+' with plus_as_space. Fails with invalid_percent_encoding when a '%' is not followed by two
/// hexadecimal digits.
auto decode(std::string_view text, decode_options options = {}) -> result<std::string>;

/// Checks that `text` holds only bytes of `allowed` and valid "%XX". The first offending byte from the left decides
/// the error: invalid_percent_encoding for a '%' not followed by two hexadecimal digits, invalid_character for a byte
/// that is neither in `allowed` nor a '%'.
constexpr auto validate(std::string_view text, const charset& allowed) noexcept -> result<void>;

} // namespace uripp

#include "uripp/impl/percent_encoding.ipp"
