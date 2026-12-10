#pragma once

#include "uripp/percent_encoding.hpp"

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

namespace uripp {

inline auto encode(std::string_view bytes, const charset& allowed, encode_options options) -> std::string {
    std::string out(detail::encoded_length(bytes, allowed, options.space_as_plus), '\0');
    detail::encode_into(out.data(), bytes, allowed, options.space_as_plus);
    return out;
}

inline auto decode(std::string_view text, decode_options options) -> result<std::string> {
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
