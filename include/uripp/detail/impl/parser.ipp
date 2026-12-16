#pragma once

#include "uripp/detail/parser.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>

namespace uripp::detail {

constexpr auto scheme_length(std::string_view text) noexcept -> std::size_t {
    const char* const p = text.data();
    const std::size_t n = text.size();
    if (n == 0 || !alpha_chars.contains(p[0])) {
        return 0;
    }
    std::size_t length = 1;
    while (length < n && scheme_chars.contains(p[length])) {
        ++length;
    }
    return length;
}

constexpr auto parse_offsets(std::string_view text, grammar g, std::size_t max_input_length) noexcept
    -> result<offset_table> {
    const std::size_t limit = input_limit(max_input_length);
    const std::size_t n = text.size();
    if (n > limit) {
        return std::unexpected{error::input_too_long};
    }
    const char* const p = text.data();

    // Without a ':' after them, the scheme bytes are the start of the first segment of a relative path, where all of
    // them are allowed, so they are not read again.
    const std::size_t scheme_end = scheme_length(text);
    const bool has_scheme = scheme_end > 0 && scheme_end < n && p[scheme_end] == ':';
    if (has_scheme && g == grammar::relative_ref) {
        return std::unexpected{error::scheme_not_allowed};
    }
    if (!has_scheme && (g == grammar::uri || g == grammar::absolute_uri)) {
        return std::unexpected{error::missing_scheme};
    }
    const std::size_t e1 = has_scheme ? scheme_end + 1 : 0;

    std::size_t pos = e1;
    authority_ends authority{.user_end = pos, .host_begin = pos, .host_end = pos, .end = pos};
    const bool has_authority = n - pos >= 2 && p[pos] == '/' && p[pos + 1] == '/';
    if (has_authority) {
        const std::size_t begin = pos + 2;
        const result<authority_ends> ends = check_authority(text, begin, scan_authority(text, begin, true));
        if (!ends) {
            return std::unexpected{ends.error()};
        }
        authority = *ends;
        pos = authority.end;
    }

    // The path, up to the first '?' or '#'. Without a scheme and an authority, a path that does not start with
    // '/' is a relative path, whose first segment must not contain ':'.
    result<std::size_t> path_end = pos;
    if (!has_scheme && !has_authority && (n == 0 || p[0] != '/')) {
        const result<std::size_t> first_end = skip_allowed(text, scheme_end, segment_nc_chars);
        if (!first_end) {
            return std::unexpected{first_end.error()};
        }
        if (*first_end < n && p[*first_end] == ':') {
            return std::unexpected{error::colon_in_first_segment};
        }
        path_end = *first_end < n && p[*first_end] == '/' ? skip_allowed(text, *first_end, path_chars) : first_end;
    } else {
        path_end = skip_allowed(text, pos, path_chars);
    }
    if (!path_end) {
        return std::unexpected{path_end.error()};
    }
    pos = *path_end;
    const std::size_t e6 = pos;
    if (pos < n && p[pos] != '?' && p[pos] != '#') {
        return std::unexpected{error::invalid_character};
    }

    // The query, up to the first '#'.
    if (pos < n && p[pos] == '?') {
        const result<std::size_t> query_end = skip_allowed(text, pos + 1, query_chars);
        if (!query_end) {
            return std::unexpected{query_end.error()};
        }
        pos = *query_end;
        if (pos < n && p[pos] != '#') {
            return std::unexpected{error::invalid_character};
        }
    }
    const std::size_t e7 = pos;

    // The fragment, to the end of the text.
    if (pos < n) {
        if (g == grammar::absolute_uri) {
            return std::unexpected{error::fragment_not_allowed};
        }
        const result<void> fragment = validate(slice(text, text_range{.begin = pos + 1, .end = n}), fragment_chars);
        if (!fragment) {
            return std::unexpected{fragment.error()};
        }
    }

    // Every end is at most n, so to_offset cannot fail here, but it is the library's only narrowing to std::uint32_t.
    const std::array<std::size_t, 7> ends{
        e1, authority.user_end, authority.host_begin, authority.host_end, authority.end, e6, e7};
    std::array<std::uint32_t, 7> offsets{};
    for (std::size_t k = 0; k < ends.size(); ++k) {
        const result<std::uint32_t> offset = to_offset(ends[k], error::input_too_long);
        if (!offset) {
            return std::unexpected{offset.error()};
        }
        offsets[k] = *offset;
    }
    return access::construct<offset_table>(offsets, authority.kind);
}

constexpr auto parse_origin_form_table(std::string_view text, std::size_t max_input_length) noexcept
    -> result<origin_form_table> {
    const std::size_t n = text.size();
    if (n > input_limit(max_input_length)) {
        return std::unexpected{error::input_too_long};
    }
    const char* const p = text.data();
    if (n == 0 || p[0] != '/') {
        return std::unexpected{error::missing_leading_slash};
    }

    // The same reads as a path and a query of parse_offsets, but a leading "//" starts no authority.
    const result<std::size_t> path_end = skip_allowed(text, 0, path_chars);
    if (!path_end) {
        return std::unexpected{path_end.error()};
    }
    std::size_t pos = *path_end;
    if (pos < n && p[pos] == '?') {
        const result<std::size_t> query_end = skip_allowed(text, pos + 1, query_chars);
        if (!query_end) {
            return std::unexpected{query_end.error()};
        }
        pos = *query_end;
    }
    if (pos < n) {
        return std::unexpected{p[pos] == '#' ? error::fragment_not_allowed : error::invalid_character};
    }

    const result<std::uint32_t> offset = to_offset(*path_end, error::input_too_long);
    if (!offset) {
        return std::unexpected{offset.error()};
    }
    return access::construct<origin_form_table>(*offset);
}

constexpr auto parse_authority_table(std::string_view text, std::size_t max_input_length) noexcept
    -> result<authority_table> {
    if (text.size() > input_limit(max_input_length)) {
        return std::unexpected{error::input_too_long};
    }
    // The first step of split_authority: the authority ends at the end of the text.
    const result<authority_ends> ends = check_authority(text, 0, scan_authority(text, 0, false));
    if (!ends) {
        return std::unexpected{ends.error()};
    }
    const std::array<std::size_t, 3> positions{ends->user_end, ends->host_begin, ends->host_end};
    std::array<std::uint32_t, 3> offsets{};
    for (std::size_t k = 0; k < positions.size(); ++k) {
        const result<std::uint32_t> offset = to_offset(positions[k], error::input_too_long);
        if (!offset) {
            return std::unexpected{offset.error()};
        }
        offsets[k] = *offset;
    }
    return access::construct<authority_table>(offsets[0], offsets[1], offsets[2], ends->kind);
}

constexpr auto validate_component(component c, std::string_view value) noexcept -> result<void> {
    const std::size_t n = value.size();
    switch (c) {
    case component::scheme:
        if (n == 0) {
            return std::unexpected{error::missing_scheme};
        }
        if (scheme_length(value) != n) {
            return std::unexpected{error::invalid_character};
        }
        return {};
    case component::authority: {
        const result<authority_split> split = split_authority(value);
        if (!split) {
            return std::unexpected{split.error()};
        }
        return {};
    }
    case component::userinfo:
        return validate(value, userinfo_chars);
    case component::user:
        return validate(value, user_chars);
    case component::password:
        return validate(value, password_chars);
    case component::host: {
        if (n == 0 || value[0] != '[') {
            return validate(value, host_name_chars);
        }
        const std::size_t close = find_char(value, ']');
        const result<host_kind> kind = check_ip_literal(value, 0, close);
        if (!kind) {
            return std::unexpected{kind.error()};
        }
        if (close + 1 < n) {
            return std::unexpected{error::invalid_character};
        }
        return {};
    }
    case component::port:
        return check_port(value);
    case component::path:
        return validate(value, path_chars);
    case component::query:
        return validate(value, query_chars);
    case component::fragment:
        return validate(value, fragment_chars);
    }
    return {};
}

constexpr auto check_path(std::string_view text, std::size_t max_input_length) noexcept -> result<void> {
    if (text.size() > input_limit(max_input_length)) {
        return std::unexpected{error::input_too_long};
    }
    return validate_component(component::path, text);
}

constexpr auto check_query(std::string_view text, std::size_t max_input_length) noexcept -> result<void> {
    if (text.size() > input_limit(max_input_length)) {
        return std::unexpected{error::input_too_long};
    }
    return validate_component(component::query, text);
}

} // namespace uripp::detail
