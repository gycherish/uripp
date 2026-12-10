#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

namespace uripp {

/// Percent-encodes every byte of `bytes` that is not in `allowed`, with uppercase hexadecimal digits. '%' is always
/// encoded, and an existing "%XX" is not recognized: "%41" becomes "%2541". It never fails, and allocates once; it
/// does not check max_length, which bounds a URI value, not an encoded component.
inline auto encode(std::string_view bytes, const charset& allowed, encode_options options = {}) -> std::string {
    std::string out(detail::encoded_length(bytes, allowed, options.space_as_plus), '\0');
    std::size_t written = 0;
    for (const char c : bytes) {
        switch (detail::encoding_of(c, allowed, options.space_as_plus)) {
        case detail::byte_encoding::plus:
            out[written++] = '+';
            break;
        case detail::byte_encoding::literal:
            out[written++] = c;
            break;
        case detail::byte_encoding::percent: {
            const unsigned int b = static_cast<unsigned char>(c);
            out[written++] = '%';
            out[written++] = detail::hex_upper(b >> 4U);
            out[written++] = detail::hex_upper(b & 0xFU);
            break;
        }
        }
    }
    return out;
}

/// Decodes each "%XX" to one byte in a single pass, so a decoded '%' is never decoded again; other bytes stay as they
/// are, except '+' with plus_as_space. Fails with invalid_percent_encoding when a '%' is not followed by two
/// hexadecimal digits.
inline auto decode(std::string_view text, decode_options options = {}) -> result<std::string> {
    std::string out;
    out.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
        if (text[pos] == '%' && !detail::is_percent_encoding(text, pos)) {
            return std::unexpected{error::invalid_percent_encoding};
        }
        const detail::decoded_byte decoded = detail::decode_at(text, pos, options.plus_as_space);
        out.push_back(decoded.value);
        pos = decoded.next;
    }
    return out;
}

/// Checks that `text` holds only bytes of `allowed` and valid "%XX". The first offending byte from the left decides
/// the error: invalid_percent_encoding for a '%' not followed by two hexadecimal digits, invalid_character for a byte
/// that is neither in `allowed` nor a '%'.
constexpr auto validate(std::string_view text, const charset& allowed) noexcept -> result<void> {
    const result<std::size_t> end = detail::skip_allowed(text, 0, allowed);
    if (!end) {
        return std::unexpected{end.error()};
    }
    if (*end != text.size()) {
        return std::unexpected{error::invalid_character};
    }
    return {};
}

} // namespace uripp
