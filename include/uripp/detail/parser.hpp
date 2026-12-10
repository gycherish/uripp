#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

namespace uripp::detail {

inline constexpr std::size_t no_position = std::string_view::npos;

/// The delimiters of an authority, found by one scan before any byte of it is checked.
struct authority_marks {
    std::size_t end{};
    /// The first '@', or no_position.
    std::size_t at{no_position};
    /// The first ':' before the first '@', or no_position.
    std::size_t userinfo_colon{no_position};
    /// The first ':' after the start of the host, or no_position.
    std::size_t colon{no_position};
    /// The first ']' after the start of the host, or no_position.
    std::size_t bracket{no_position};
};

/// Finds the delimiters of the authority that starts at `begin`. With `stop_at_delimiters` it ends at the first
/// '/', '?' or '#' (RFC 3986 section 3.2); otherwise it ends at the end of the text, as when a whole authority
/// component is validated. It checks nothing.
constexpr auto scan_authority(std::string_view text, std::size_t begin, bool stop_at_delimiters) noexcept
    -> authority_marks {
    const char* const p = text.data();
    const std::size_t n = text.size();
    authority_marks marks{.end = n};
    std::size_t i = begin;
    while (true) {
        // Most bytes are none of these. Skipping them takes one statement each and no call, which matters in
        // constant evaluation, where both count against the compiler's step limit.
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

/// Checks the content of an IP literal, the bytes after its '[': the kind of the host when `closed`, a ']' ends the
/// content, and the content is an IPv6 address or an IPvFuture; otherwise invalid_ip_literal.
constexpr auto check_ip_literal(std::string_view content, bool closed) noexcept -> result<host_kind> {
    const bool future = !content.empty() && (content[0] == 'v' || content[0] == 'V');
    const bool valid = future ? parse_ipvfuture(content).has_value() : parse_ipv6(content).has_value();
    if (!closed || !valid) {
        return std::unexpected{error::invalid_ip_literal};
    }
    return future ? host_kind::ipvfuture : host_kind::ipv6;
}

/// The ends of the parts of an authority, as an offset table records them.
struct authority_parts {
    /// The end of `"//" user`: the ':' of the userinfo, or its '@', or the start of the host.
    std::size_t user_end{};
    /// The start of the host: after the '@', or the start of the authority.
    std::size_t host_begin{};
    std::size_t host_end{};
    /// The end of the authority, and of its port.
    std::size_t end{};
    host_kind kind{host_kind::none};
};

/// Checks, from left to right, the userinfo, the host and the port of the authority that starts at `begin` and
/// whose delimiters are `marks`; each byte is checked against the rule of the component it belongs to.
constexpr auto check_authority(std::string_view text, std::size_t begin, const authority_marks& marks) noexcept
    -> result<authority_parts> {
    const std::size_t end = marks.end;
    authority_parts parts{.user_end = begin, .host_begin = begin, .host_end = begin, .end = end};
    if (marks.at != no_position) {
        // '@' is not a userinfo byte, so the scan stops at the first '@' at the latest.
        const result<std::size_t> stop = skip_allowed(text, begin, userinfo_chars);
        if (!stop) {
            return std::unexpected{stop.error()};
        }
        if (*stop != marks.at) {
            return std::unexpected{error::invalid_character};
        }
        parts.user_end = marks.userinfo_colon != no_position ? marks.userinfo_colon : marks.at;
        parts.host_begin = marks.at + 1;
    }

    const std::size_t host = parts.host_begin;
    if (host < end && text[host] == '[') {
        const bool closed = marks.bracket != no_position;
        const std::size_t close = closed ? marks.bracket : end;
        const result<host_kind> kind =
            check_ip_literal(std::string_view{text.data() + host + 1, close - host - 1}, closed);
        if (!kind) {
            return std::unexpected{kind.error()};
        }
        parts.kind = *kind;
        parts.host_end = close + 1;
        if (parts.host_end < end && text[parts.host_end] != ':') {
            return std::unexpected{error::invalid_character};
        }
    } else {
        const std::size_t colon = marks.colon != no_position ? marks.colon : end;
        // ':' is not a host name byte, so the scan stops at `colon` at the latest.
        const result<std::size_t> stop = skip_allowed(text, host, host_name_chars);
        if (!stop) {
            return std::unexpected{stop.error()};
        }
        if (*stop != colon) {
            return std::unexpected{error::invalid_character};
        }
        const bool ipv4 = parse_ipv4(std::string_view{text.data() + host, colon - host}).has_value();
        parts.kind = ipv4 ? host_kind::ipv4 : host_kind::name;
        parts.host_end = colon;
    }

    if (parts.host_end < end) {
        // The host ends at a ':': the port follows, digits only, possibly none.
        const char* const p = text.data();
        std::size_t i = parts.host_end + 1;
        while (i < end && digit_chars.contains(p[i])) {
            ++i;
        }
        if (i < end) {
            return std::unexpected{error::invalid_port};
        }
    }
    return parts;
}

/// Where the parts of an authority are, in the text that split_authority checked.
struct authority_split {
    std::optional<text_range> user{};
    std::optional<text_range> password{};
    text_range host{};
    std::optional<text_range> port{};
};

/// Checks `value` as a whole authority component, so a '/', '?' or '#' is an error of the component it falls in, and
/// gives where its user, password, host and port are; each optional is empty exactly when its component is missing.
constexpr auto split_authority(std::string_view value) noexcept -> result<authority_split> {
    const authority_marks marks = scan_authority(value, 0, false);
    const result<authority_parts> parts = check_authority(value, 0, marks);
    if (!parts) {
        return std::unexpected{parts.error()};
    }
    authority_split split{.host = text_range{.begin = parts->host_begin, .end = parts->host_end}};
    if (marks.at != no_position) {
        split.user = text_range{.begin = 0, .end = parts->user_end};
        if (marks.userinfo_colon != no_position) {
            split.password = text_range{.begin = marks.userinfo_colon + 1, .end = marks.at};
        }
    }
    if (parts->host_end < parts->end) {
        split.port = text_range{.begin = parts->host_end + 1, .end = parts->end};
    }
    return split;
}

/// The longest input that parse_offsets accepts with the limit `max_input_length`: a limit above max_length counts as
/// max_length.
constexpr auto input_limit(std::size_t max_input_length) noexcept -> std::size_t {
    return max_input_length < max_length ? max_input_length : max_length;
}

/// Parses text against a grammar: the offset table of its components, or the error of the first offending byte from
/// the left; a scheme that the grammar requires and the text lacks is reported before anything else. Text longer
/// than input_limit(max_input_length) is input_too_long whatever its content: uripp::parse passes the limit of its
/// options, and the default, max_length, is for text the library has assembled itself. It does not keep the text,
/// never allocates, and runs in constant evaluation.
constexpr auto parse_offsets(std::string_view text, grammar g = grammar::uri_reference,
    std::size_t max_input_length = max_length) noexcept -> result<offset_table> {
    const std::size_t limit = input_limit(max_input_length);
    const std::size_t n = text.size();
    if (n > limit) {
        return std::unexpected{error::input_too_long};
    }
    const char* const p = text.data();

    // The scheme: a letter, scheme bytes, then ':'. Without the ':' the bytes read are the start of the first
    // segment of a relative path, where all of them are allowed, so they are not read again.
    std::size_t scheme_end = 0;
    if (n > 0 && alpha_chars.contains(p[0])) {
        scheme_end = 1;
        while (scheme_end < n && scheme_chars.contains(p[scheme_end])) {
            ++scheme_end;
        }
    }
    const bool has_scheme = scheme_end > 0 && scheme_end < n && p[scheme_end] == ':';
    if (has_scheme && g == grammar::relative_ref) {
        return std::unexpected{error::scheme_not_allowed};
    }
    if (!has_scheme && (g == grammar::uri || g == grammar::absolute_uri)) {
        return std::unexpected{error::missing_scheme};
    }
    const std::size_t e1 = has_scheme ? scheme_end + 1 : 0;

    std::size_t pos = e1;
    authority_parts authority{.user_end = pos, .host_begin = pos, .host_end = pos, .end = pos};
    const bool has_authority = n - pos >= 2 && p[pos] == '/' && p[pos + 1] == '/';
    if (has_authority) {
        const std::size_t begin = pos + 2;
        const result<authority_parts> parts = check_authority(text, begin, scan_authority(text, begin, true));
        if (!parts) {
            return std::unexpected{parts.error()};
        }
        authority = *parts;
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
        const result<std::size_t> fragment_end = skip_allowed(text, pos + 1, fragment_chars);
        if (!fragment_end) {
            return std::unexpected{fragment_end.error()};
        }
        if (*fragment_end < n) {
            return std::unexpected{error::invalid_character};
        }
    }

    // Every end is at most n, which is at most max_length, so narrowing cannot fail.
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

/// Checks the original form of one component against its own syntax, as when a URI value sets it. The path is checked
/// without context: the prefix that makes a path legal where it goes is added by the assembly of components
/// (legality_prefix), so it is no error here.
constexpr auto validate_component(component c, std::string_view value) noexcept -> result<void> {
    const std::size_t n = value.size();
    switch (c) {
    case component::scheme: {
        if (n == 0) {
            return std::unexpected{error::missing_scheme};
        }
        if (!alpha_chars.contains(value[0])) {
            return std::unexpected{error::invalid_character};
        }
        for (std::size_t i = 1; i < n; ++i) {
            if (!scheme_chars.contains(value[i])) {
                return std::unexpected{error::invalid_character};
            }
        }
        return {};
    }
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
        const std::size_t bracket = value.find(']');
        const bool closed = bracket != no_position;
        const std::size_t close = closed ? bracket : n;
        const result<host_kind> kind = check_ip_literal(std::string_view{value.data() + 1, close - 1}, closed);
        if (!kind) {
            return std::unexpected{kind.error()};
        }
        if (close + 1 < n) {
            return std::unexpected{error::invalid_character};
        }
        return {};
    }
    case component::port:
        for (std::size_t i = 0; i < n; ++i) {
            if (!digit_chars.contains(value[i])) {
                return std::unexpected{error::invalid_port};
            }
        }
        return {};
    case component::path:
        return validate(value, path_chars);
    case component::query:
        return validate(value, query_chars);
    case component::fragment:
        return validate(value, fragment_chars);
    }
    return {};
}

} // namespace uripp::detail
