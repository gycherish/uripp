#pragma once

#include "uripp/detail/authority.hpp"

#include <cstddef>
#include <expected>
#include <string_view>

namespace uripp::detail {

constexpr auto scan_authority(std::string_view text, std::size_t begin, bool stop_at_delimiters) noexcept
    -> authority_marks {
    const char* const p = text.data();
    const std::size_t n = text.size();
    authority_marks marks{.end = n};
    std::size_t i = begin;
    while (true) {
        // A tight loop over a raw pointer keeps constant evaluation within the step limit.
        while (i < n && p[i] != '/' && p[i] != '?' && p[i] != '#' && p[i] != '@' && p[i] != ':' && p[i] != ']') {
            ++i;
        }
        if (i >= n) {
            return marks;
        }
        const char c = p[i];
        if (c == '@') {
            if (marks.at == no_position) {
                // The host starts after the first '@': forget the ':' and ']' of the userinfo.
                marks.at = i;
                marks.userinfo_colon = marks.colon;
                marks.colon = no_position;
                marks.bracket = no_position;
            }
        } else if (c == ':') {
            if (marks.colon == no_position) {
                marks.colon = i;
            }
        } else if (c == ']') {
            if (marks.bracket == no_position) {
                marks.bracket = i;
            }
        } else if (stop_at_delimiters) {
            // A '/', '?' or '#'.
            marks.end = i;
            return marks;
        }
        ++i;
    }
}

constexpr auto check_ip_literal(std::string_view text, std::size_t open, std::size_t close) noexcept
    -> result<host_kind> {
    if (close == no_position) {
        return std::unexpected{error::invalid_ip_literal};
    }
    const std::string_view content = slice(text, text_range{.begin = open + 1, .end = close});
    const bool future = !content.empty() && (content[0] == 'v' || content[0] == 'V');
    const bool valid = future ? parse_ipvfuture(content).has_value() : parse_ipv6(content).has_value();
    if (!valid) {
        return std::unexpected{error::invalid_ip_literal};
    }
    return future ? host_kind::ipvfuture : host_kind::ipv6;
}

constexpr auto check_port(std::string_view port) noexcept -> result<void> {
    const char* const p = port.data();
    const std::size_t n = port.size();
    std::size_t i = 0;
    while (i < n && digit_chars.contains(p[i])) {
        ++i;
    }
    if (i < n) {
        return std::unexpected{error::invalid_port};
    }
    return {};
}

constexpr auto check_authority(std::string_view text, std::size_t begin, const authority_marks& marks) noexcept
    -> result<authority_ends> {
    const std::size_t end = marks.end;
    authority_ends ends{.user_end = begin, .host_begin = begin, .host_end = begin, .end = end};
    if (marks.at != no_position) {
        const result<void> userinfo =
            validate(slice(text, text_range{.begin = begin, .end = marks.at}), userinfo_chars);
        if (!userinfo) {
            return std::unexpected{userinfo.error()};
        }
        ends.user_end = marks.userinfo_colon != no_position ? marks.userinfo_colon : marks.at;
        ends.host_begin = marks.at + 1;
    }

    const std::size_t host = ends.host_begin;
    if (host < end && text[host] == '[') {
        const result<host_kind> kind = check_ip_literal(text, host, marks.bracket);
        if (!kind) {
            return std::unexpected{kind.error()};
        }
        ends.kind = *kind;
        ends.host_end = marks.bracket + 1;
        if (ends.host_end < end && text[ends.host_end] != ':') {
            return std::unexpected{error::invalid_character};
        }
    } else {
        const std::size_t colon = marks.colon != no_position ? marks.colon : end;
        const std::string_view name = slice(text, text_range{.begin = host, .end = colon});
        const result<void> valid = validate(name, host_name_chars);
        if (!valid) {
            return std::unexpected{valid.error()};
        }
        ends.kind = parse_ipv4(name).has_value() ? host_kind::ipv4 : host_kind::name;
        ends.host_end = colon;
    }

    if (ends.host_end < end) {
        const result<void> port = check_port(slice(text, text_range{.begin = ends.host_end + 1, .end = end}));
        if (!port) {
            return std::unexpected{port.error()};
        }
    }
    return ends;
}

constexpr auto split_authority(std::string_view value) noexcept -> result<authority_split> {
    const result<authority_ends> ends = check_authority(value, 0, scan_authority(value, 0, false));
    if (!ends) {
        return std::unexpected{ends.error()};
    }
    // As in an offset table: a userinfo puts its '@' before the host, and its password is a ':' and at least the '@'.
    authority_split split{.host = text_range{.begin = ends->host_begin, .end = ends->host_end}};
    if (ends->host_begin > ends->user_end) {
        split.user = text_range{.begin = 0, .end = ends->user_end};
        if (ends->host_begin - ends->user_end >= 2) {
            split.password = text_range{.begin = ends->user_end + 1, .end = ends->host_begin - 1};
        }
    }
    if (ends->host_end < ends->end) {
        split.port = text_range{.begin = ends->host_end + 1, .end = ends->end};
    }
    return split;
}

} // namespace uripp::detail
