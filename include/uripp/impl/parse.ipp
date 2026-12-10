#pragma once

#include "uripp/parse.hpp"

#include <cstddef>
#include <expected>
#include <string_view>

namespace uripp {

constexpr auto parse(std::string_view text, grammar g, parse_options options) noexcept -> result<uri_view> {
    const result<detail::offset_table> offsets = detail::parse_offsets(text, g, options.max_input_length);
    if (!offsets) {
        return std::unexpected{offsets.error()};
    }
    return detail::access::construct<uri_view>(text, *offsets);
}

inline namespace literals {

consteval auto operator""_uri(const char* text, std::size_t size) noexcept -> uri_view {
    const result<uri_view> view = uripp::parse(std::string_view{text, size});
    if (!view) {
        detail::uri_literal_failed(view.error());
    }
    return *view;
}

} // namespace literals

} // namespace uripp
