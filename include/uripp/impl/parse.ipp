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

constexpr auto parse_origin_form(std::string_view text, parse_options options) noexcept -> result<origin_form_view> {
    const result<detail::origin_form_table> table = detail::parse_origin_form_table(text, options.max_input_length);
    if (!table) {
        return std::unexpected{table.error()};
    }
    return detail::access::construct<origin_form_view>(text, *table);
}

constexpr auto parse_authority(std::string_view text, parse_options options) noexcept -> result<authority_view> {
    const result<detail::authority_table> table = detail::parse_authority_table(text, options.max_input_length);
    if (!table) {
        return std::unexpected{table.error()};
    }
    return detail::access::construct<authority_view>(text, *table);
}

constexpr auto parse_path(std::string_view text, parse_options options) noexcept -> result<segments_view> {
    const result<void> checked = detail::check_path(text, options.max_input_length);
    if (!checked) {
        return std::unexpected{checked.error()};
    }
    return detail::access::construct<segments_view>(text);
}

constexpr auto parse_query(std::string_view text, const query_rules& rules, parse_options options) noexcept
    -> result<params_view> {
    const result<void> checked = detail::check_query(text, options.max_input_length);
    if (!checked) {
        return std::unexpected{checked.error()};
    }
    return detail::access::construct<params_view>(text, rules);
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
