#pragma once

#include "rfc_reference.hpp"
#include "uripp/authority_view.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/normalize.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/resolve.hpp"
#include "uripp/scheme.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The invariants that the fuzz targets check, as functions that the fuzz targets run on their inputs and the unit
// tests on generated ones. Each gives a description of the first invariant that does not hold, and nothing when all
// hold. They use no test framework, so that a fuzz target can include them.

namespace uripp_test {

/// A description of the first invariant that does not hold; nothing when all hold.
using mismatch = std::optional<std::string>;

inline auto broken(std::string_view what, std::string_view text) -> mismatch {
    return std::string{what} + ": \"" + std::string{text} + "\"";
}

/// The error of a result, or nothing when it holds a value, so that one comparison checks both and prints either.
template <class T> auto error_of(const uripp::result<T>& r) -> std::optional<uripp::error> {
    if (r) {
        return std::nullopt;
    }
    return r.error();
}

inline auto all_bytes() -> std::string {
    std::string bytes(256, '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>(i);
    }
    return bytes;
}

inline auto forbidden_in_decoded_host() -> std::string {
    std::string bytes = "/\\?#@:[]%";
    for (int b = 0; b <= 0x20; ++b) {
        bytes.push_back(static_cast<char>(b));
    }
    bytes.push_back('\x7F');
    return bytes;
}

inline auto ascii_lowercase(std::string text) -> std::string {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

inline auto offset_in(std::string_view whole, std::string_view part) -> std::size_t {
    return static_cast<std::size_t>(part.data() - whole.data());
}

/// Reads a fuzz input from the front: single bytes that choose what to do, and texts, each a byte n followed by n
/// bytes. Past the end, a byte is 0 and a text is cut short.
class input_reader {
public:
    explicit input_reader(std::string_view input) noexcept : m_rest{input} {}

    [[nodiscard]] auto empty() const noexcept -> bool { return m_rest.empty(); }

    auto byte() noexcept -> std::uint8_t {
        if (m_rest.empty()) {
            return 0;
        }
        const auto b = static_cast<std::uint8_t>(m_rest.front());
        m_rest.remove_prefix(1);
        return b;
    }

    auto text() noexcept -> std::string_view {
        const std::size_t length = byte();
        const std::size_t n = std::min(length, m_rest.size());
        const std::string_view t = m_rest.substr(0, n);
        m_rest.remove_prefix(n);
        return t;
    }

    auto rest() noexcept -> std::string_view { return std::exchange(m_rest, std::string_view{}); }

private:
    std::string_view m_rest{};
};

/// `text` as input_reader::text reads it: a byte with its length, at most 255, then its bytes.
inline auto sized(std::string_view text) -> std::string {
    const std::string_view kept = text.substr(0, 255);
    return static_cast<char>(kept.size()) + std::string{kept};
}

/// The query rules that the low three bits of `bits` select.
inline auto rules_of(unsigned bits) -> uripp::query_rules {
    return uripp::query_rules{.semicolon_separator = (bits & 1U) != 0,
        .plus_as_space = (bits & 2U) != 0,
        .case_insensitive_keys = (bits & 4U) != 0};
}

/// The steps whose bits are set in `bits`, the first step in the lowest bit; 512 values cover every combination.
inline auto steps_of(unsigned bits) -> uripp::normalize_steps {
    const auto bit = [bits](unsigned i) -> bool { return ((bits >> i) & 1U) != 0; };
    return uripp::normalize_steps{.lowercase_scheme = bit(0),
        .decode_unreserved = bit(1),
        .uppercase_percent_encoding = bit(2),
        .lowercase_host = bit(3),
        .canonical_ipv6 = bit(4),
        .remove_dot_segments = bit(5),
        .empty_path_as_slash = bit(6),
        .remove_empty_port = bit(7),
        .remove_default_port = bit(8)};
}

/// The position of `it` in `range`; the size of the range when `it` is not in it, rather than a walk past its end.
template <class Range, class Iterator> auto index_of(const Range& range, const Iterator& it) -> std::size_t {
    std::size_t i = 0;
    for (auto x = range.begin(); x != it && x != range.end(); ++x) {
        ++i;
    }
    return i;
}

/// The elements of `range` from the last to the first, by --it from end(). It takes size() steps, which the views count
/// forwards; nothing when it does not end at begin(), so that a wrong step shows rather than loops.
template <class Range>
auto walk_backward(const Range& range) -> std::optional<std::vector<std::ranges::range_value_t<Range>>> {
    std::vector<std::ranges::range_value_t<Range>> elements;
    auto it = range.end();
    for (auto steps = std::ranges::distance(range); steps > 0; --steps) {
        --it;
        elements.push_back(*it);
    }
    if (it != range.begin()) {
        return std::nullopt;
    }
    return elements;
}

/// Whether the offset table of a URI value is the one its text parses to: the invariant of a value.
inline auto consistent(const uripp::uri& value) -> bool {
    const auto parsed = uripp::detail::parse_offsets(value.text());
    return parsed.has_value() && *parsed == uripp::detail::access::offsets_of(value);
}

/// The components of `u`, each with whether it exists, and the kinds of the reference and of the host, as text that
/// two parses can be compared by.
template <class Uri> auto described(const Uri& u) -> std::string {
    std::string out;
    const auto add = [&out](std::string_view name, bool exists, std::string_view text) -> void {
        out += name;
        out += exists ? "=" : " missing";
        out += exists ? text : std::string_view{};
        out += '\n';
    };
    add("scheme", u.has_scheme(), u.scheme());
    add("authority", u.has_authority(), u.authority());
    add("userinfo", u.has_userinfo(), u.userinfo());
    add("user", u.has_user(), u.user());
    add("password", u.has_password(), u.password());
    add("host", u.has_host(), u.host());
    add("port", u.has_port(), u.port());
    add("path", true, u.path());
    add("query", u.has_query(), u.query());
    add("fragment", u.has_fragment(), u.fragment());
    out += "host kind " + std::to_string(static_cast<int>(u.host_kind()));
    out += "\nreference kind " + std::to_string(static_cast<int>(u.reference_kind()));
    return out;
}

// Parsing.

/// A view and a value parse `text` to the same components; the URI reference grammar takes exactly what the URI or
/// the relative reference grammar takes, with the same components, and the absolute URI grammar what the URI grammar
/// takes without a fragment.
inline auto parse_mismatch(std::string_view text) -> mismatch {
    const uripp::result<uripp::uri_view> view = uripp::parse(text);
    const uripp::result<uripp::uri> value = uripp::uri::parse(text);
    if (error_of(view) != error_of(value)) {
        return broken("a view and a value parse differently", text);
    }
    const uripp::result<uripp::uri_view> as_uri = uripp::parse(text, uripp::grammar::uri);
    const uripp::result<uripp::uri_view> as_relative = uripp::parse(text, uripp::grammar::relative_ref);
    const uripp::result<uripp::uri_view> as_absolute = uripp::parse(text, uripp::grammar::absolute_uri);
    if (!view) {
        if (as_uri || as_relative || as_absolute) {
            return broken("a grammar takes what the URI reference grammar does not", text);
        }
        return std::nullopt;
    }
    if (!value || value->text() != text || described(*value) != described(*view) || !consistent(*value)) {
        return broken("a view and a value have different components", text);
    }
    if (as_uri.has_value() != view->has_scheme() || as_relative.has_value() == view->has_scheme()) {
        return broken("the URI and the relative reference grammars do not split the URI references", text);
    }
    const uripp::uri_view either = as_uri.has_value() ? *as_uri : as_relative.value_or(uripp::uri_view{});
    if (described(either) != described(*view)) {
        return broken("the URI or the relative reference grammar gives other components", text);
    }
    if (as_absolute.has_value() != (as_uri.has_value() && !as_uri->has_fragment()) ||
        (as_absolute.has_value() && described(*as_absolute) != described(*view))) {
        return broken("the absolute URI grammar is not the URI grammar without a fragment", text);
    }
    return std::nullopt;
}

// Parsing the parts of a URI.

/// The segments of `path`, which must be their text: backward is forward reversed; the segments joined with '/' after
/// the leading one of an absolute path give the path back; front() and back() are the first and the last.
inline auto segments_mismatch(const uripp::segments_view& segments, std::string_view path) -> mismatch {
    const std::vector<std::string_view> forward{segments.begin(), segments.end()};
    const auto backward = walk_backward(segments);
    if (!backward || backward->size() != forward.size()) {
        return broken("walking the segments backward does not end at the first", path);
    }
    for (std::size_t i = 0; i < forward.size(); ++i) {
        const std::string_view b = (*backward)[forward.size() - 1 - i];
        if (b.data() != forward[i].data() || b.size() != forward[i].size()) {
            return broken("the segments walked backward are not those walked forward", path);
        }
    }
    if (segments.size() != forward.size() || segments.is_absolute() != path.starts_with('/')) {
        return broken("size() or is_absolute() is wrong", path);
    }
    const std::size_t rest = segments.is_absolute() ? 1 : 0;
    if (rest == path.size()) {
        return forward.empty() ? mismatch{} : broken("an empty path has segments", path);
    }
    if (forward.size() != static_cast<std::size_t>(std::ranges::count(path.substr(rest), '/')) + 1) {
        return broken("the segments are not the parts between the slashes", path);
    }
    std::size_t next = rest;
    for (const std::string_view segment : forward) {
        if (offset_in(path, segment) != next || segment.contains('/')) {
            return broken("a segment is not the part between two slashes", path);
        }
        next = offset_in(path, segment) + segment.size() + 1;
    }
    if (next != path.size() + 1) {
        return broken("the last segment does not end the path", path);
    }
    if (segments.front().data() != forward.front().data() || segments.front().size() != forward.front().size() ||
        segments.back().data() != forward.back().data() || segments.back().size() != forward.back().size()) {
        return broken("front() or back() is not the first or the last segment", path);
    }
    return std::nullopt;
}

/// The parameters of `query`, which must be their text, split by `rules`: backward is forward reversed; the
/// parameters joined with the separators give the query back; and find, find_last and count agree with a forward walk
/// that compares decoded keys.
inline auto params_mismatch(const uripp::params_view& params, std::string_view query, const uripp::query_rules& rules)
    -> mismatch {
    const std::vector<uripp::param_view> forward{params.begin(), params.end()};
    const auto backward = walk_backward(params);
    if (!backward || backward->size() != forward.size()) {
        return broken("walking the parameters backward does not end at the first", query);
    }
    for (std::size_t i = 0; i < forward.size(); ++i) {
        const uripp::param_view& b = (*backward)[forward.size() - 1 - i];
        const uripp::param_view& f = forward[i];
        if (b.text().data() != f.text().data() || b.text().size() != f.text().size() ||
            b.key().size() != f.key().size() || b.value().data() != f.value().data() ||
            b.value().size() != f.value().size() || b.has_value() != f.has_value()) {
            return broken("the parameters walked backward are not those walked forward", query);
        }
    }
    if (query.empty()) {
        return forward.empty() ? mismatch{} : broken("an empty query has parameters", query);
    }
    const auto is_separator = [&rules](char c) -> bool { return c == '&' || (rules.semicolon_separator && c == ';'); };
    if (forward.size() != static_cast<std::size_t>(std::ranges::count_if(query, is_separator)) + 1) {
        return broken("the parameters are not the parts between the separators", query);
    }
    std::size_t next = 0;
    for (const uripp::param_view& param : forward) {
        const std::string_view text = param.text();
        if (offset_in(query, text) != next || std::ranges::any_of(text, is_separator) ||
            param.key().data() != text.data() || param.key().contains('=')) {
            return broken("a parameter is not the part between two separators", query);
        }
        const bool split = param.has_value()
            ? text.substr(param.key().size(), 1) == "=" && offset_in(text, param.value()) == param.key().size() + 1 &&
                param.value().size() == text.size() - param.key().size() - 1
            : param.key().size() == text.size();
        if (!split) {
            return broken("a parameter is not split at its first '='", query);
        }
        next = offset_in(query, text) + text.size() + 1;
    }
    if (next != query.size() + 1) {
        return broken("the last parameter does not end the query", query);
    }
    const auto folded = [&rules](std::string key) -> std::string {
        return rules.case_insensitive_keys ? ascii_lowercase(std::move(key)) : key;
    };
    for (const std::string& key : {forward.front().decoded_key(), forward.back().decoded_key()}) {
        std::size_t first = forward.size();
        std::size_t last = forward.size();
        std::size_t count = 0;
        for (std::size_t i = 0; i < forward.size(); ++i) {
            if (folded(forward[i].decoded_key()) == folded(key)) {
                first = count == 0 ? i : first;
                last = i;
                ++count;
            }
        }
        if (index_of(params, params.find(key)) != first || index_of(params, params.find_last(key)) != last ||
            params.count(key) != count) {
            return broken("find, find_last or count disagrees with the decoded keys", query);
        }
    }
    return std::nullopt;
}

/// When the origin-form entry takes `text`: parse reads the same path and query, unless the path starts with "//";
/// and the value of the view has them too, after a "/." prefix for such a path.
inline auto origin_form_mismatch(std::string_view text) -> mismatch {
    const uripp::result<uripp::origin_form_view> part = uripp::parse_origin_form(text);
    if (!part) {
        return std::nullopt;
    }
    if (!part->path().starts_with("//")) {
        const uripp::result<uripp::uri_view> whole = uripp::parse(text);
        if (!whole || whole->path() != part->path() || whole->has_query() != part->has_query() ||
            whole->query() != part->query() || whole->target() != part->target() ||
            whole->resource() != part->resource()) {
            return broken("the origin-form entry and parse read different paths or queries", text);
        }
    }
    const uripp::result<uripp::uri> value = uripp::uri::from_origin_form(*part);
    const std::string_view prefix = part->path().starts_with("//") ? "/." : "";
    if (!value || value->has_scheme() || value->has_authority() || value->has_fragment() ||
        value->path() != std::string{prefix} + std::string{part->path()} || value->has_query() != part->has_query() ||
        value->query() != part->query() || !consistent(*value)) {
        return broken("the value of an origin-form view has another path or query", text);
    }
    return std::nullopt;
}

/// For `text` without '/', '?' and '#': the authority entry and parse after "//" succeed or fail alike, and read the
/// same components.
inline auto authority_mismatch(std::string_view text) -> mismatch {
    if (text.find_first_of("/?#") != std::string_view::npos) {
        return std::nullopt;
    }
    const uripp::result<uripp::authority_view> part = uripp::parse_authority(text);
    const std::string with_slashes = "//" + std::string{text};
    const uripp::result<uripp::uri_view> whole = uripp::parse(with_slashes);
    if (error_of(part) != error_of(whole)) {
        return broken("the authority entry and parse after \"//\" fail differently", text);
    }
    if (!part || !whole) {
        return std::nullopt;
    }
    const bool same = whole->authority() == part->text() && whole->has_userinfo() == part->has_userinfo() &&
        whole->userinfo() == part->userinfo() && whole->has_user() == part->has_user() &&
        whole->user() == part->user() && whole->has_password() == part->has_password() &&
        whole->password() == part->password() && whole->host() == part->host() &&
        whole->host_kind() == part->host_kind() && whole->host_address() == part->host_address() &&
        whole->host_ipv4() == part->host_ipv4() && whole->host_ipv6() == part->host_ipv6() &&
        whole->has_port() == part->has_port() && whole->port() == part->port() &&
        whole->port_number() == part->port_number() && whole->host_and_port() == part->host_and_port();
    return same ? mismatch{} : broken("the authority entry and parse after \"//\" read different components", text);
}

/// For `t` without '?' and '#': the path entry and the origin-form entry on "/" and `t` succeed or fail alike, and
/// the segments of both are those of their paths.
inline auto path_entry_mismatch(std::string_view t) -> mismatch {
    const uripp::result<uripp::segments_view> path = uripp::parse_path(t);
    const std::string slash_t = "/" + std::string{t};
    const uripp::result<uripp::origin_form_view> origin_form = uripp::parse_origin_form(slash_t);
    if (error_of(path) != error_of(origin_form)) {
        return broken("the path entry and the origin-form entry after '/' fail differently", t);
    }
    if (path) {
        if (mismatch m = segments_mismatch(*path, t)) {
            return m;
        }
    }
    if (origin_form) {
        return segments_mismatch(origin_form->segments(), origin_form->path());
    }
    return std::nullopt;
}

/// For `u` without '#': the query entry and the origin-form entry on "/?" and `u` succeed or fail alike, and the
/// parameters of both are those of their queries.
inline auto query_entry_mismatch(std::string_view u, const uripp::query_rules& rules) -> mismatch {
    const uripp::result<uripp::params_view> query = uripp::parse_query(u, rules);
    const std::string slash_u = "/?" + std::string{u};
    const uripp::result<uripp::origin_form_view> origin_form = uripp::parse_origin_form(slash_u);
    if (error_of(query) != error_of(origin_form)) {
        return broken("the query entry and the origin-form entry after \"/?\" fail differently", u);
    }
    if (query) {
        if (mismatch m = params_mismatch(*query, u, rules)) {
            return m;
        }
    }
    if (origin_form) {
        return params_mismatch(origin_form->params(rules), origin_form->query(), rules);
    }
    return std::nullopt;
}

/// The entries for the parts of a URI on a fuzz input: the low three bits of the first byte select the query rules,
/// and the rest is the text. The path and the query entries get the text up to its first '?' or '#', and up to its
/// first '#'.
inline auto part_parse_mismatch(std::string_view input) -> mismatch {
    if (input.empty()) {
        return std::nullopt;
    }
    input_reader in{input};
    const uripp::query_rules rules = rules_of(in.byte());
    const std::string_view s = in.rest();
    if (mismatch m = origin_form_mismatch(s)) {
        return m;
    }
    if (mismatch m = authority_mismatch(s)) {
        return m;
    }
    // With "/" or "/?" before it, the text for the origin-form entry must stay within the default length limit.
    if (s.size() + 2 > uripp::parse_options{}.max_input_length) {
        return std::nullopt;
    }
    if (mismatch m = path_entry_mismatch(s.substr(0, s.find_first_of("?#")))) {
        return m;
    }
    return query_entry_mismatch(s.substr(0, s.find('#')), rules);
}

// IP addresses.

/// parse_ipv4_address and parse_ipv6_address take `t` exactly when the ABNF of RFC 3986 does, and when it makes a host
/// of that kind, after "//" or in brackets, with the same address; the text of the address parses back to it, and
/// host_address_kind agrees.
inline auto ip_address_mismatch(std::string_view t) -> mismatch {
    const std::string authority = "//" + std::string{t};
    const uripp::result<uripp::uri_view> as_host = uripp::parse(authority);
    const bool ipv4_host =
        as_host.has_value() && as_host->host_kind() == uripp::host_kind::ipv4 && as_host->host() == t;
    const uripp::result<uripp::ipv4_address> ipv4 = uripp::parse_ipv4_address(t);
    if (ipv4.has_value() != rfc_is_ipv4_address(t)) {
        return broken("parse_ipv4_address disagrees with the IPv4address of RFC 3986", t);
    }
    if (ipv4.has_value() != ipv4_host) {
        return broken("parse_ipv4_address disagrees with an IPv4 host", t);
    }
    if (ipv4 && (as_host->host_ipv4() != *ipv4 || ipv4->to_string() != t)) {
        return broken("an IPv4 host has another address or text", t);
    }

    const std::string literal = "//[" + std::string{t} + "]";
    const uripp::result<uripp::uri_view> as_literal = uripp::parse(literal);
    const bool ipv6_host =
        as_literal.has_value() && as_literal->host_kind() == uripp::host_kind::ipv6 && as_literal->host_address() == t;
    const uripp::result<uripp::ipv6_address> ipv6 = uripp::parse_ipv6_address(t);
    if (ipv6.has_value() != rfc_is_ipv6_address(t)) {
        return broken("parse_ipv6_address disagrees with the IPv6address of RFC 3986", t);
    }
    if (ipv6.has_value() != ipv6_host) {
        return broken("parse_ipv6_address disagrees with an IPv6 host", t);
    }
    if (ipv6) {
        if (as_literal->host_ipv6() != *ipv6 || uripp::parse_ipv6_address(ipv6->to_string()) != *ipv6) {
            return broken("an IPv6 host has another address, or its text another", t);
        }
        if (ipv6->is_v4_mapped()) {
            const std::array<std::uint8_t, 16> bytes = ipv6->to_bytes();
            const uripp::ipv4_address last{std::array<std::uint8_t, 4>{bytes[12], bytes[13], bytes[14], bytes[15]}};
            if (uripp::ipv6_address{last} != *ipv6) {
                return broken("an IPv4-mapped address does not map its last four bytes", t);
            }
        }
    }

    const uripp::host_kind expected = ipv4 ? uripp::host_kind::ipv4
        : ipv6                             ? uripp::host_kind::ipv6
                                           : uripp::host_kind::name;
    if (uripp::detail::host_address_kind(t) != expected) {
        return broken("host_address_kind disagrees with the parse functions", t);
    }
    return std::nullopt;
}

// Modification.

/// The components of a URI value in their original form; the userinfo exists exactly when the user does.
struct uri_parts {
    std::optional<std::string> scheme{};
    bool has_authority{};
    std::optional<std::string> user{};
    std::optional<std::string> password{};
    std::string host{};
    std::optional<std::string> port{};
    std::string path{};
    std::optional<std::string> query{};
    std::optional<std::string> fragment{};

    friend auto operator==(const uri_parts&, const uri_parts&) -> bool = default;
};

inline auto parts_of(const uripp::uri& u) -> uri_parts {
    return uri_parts{.scheme = text_if_exists(u.has_scheme(), u.scheme()),
        .has_authority = u.has_authority(),
        .user = text_if_exists(u.has_userinfo(), u.user()),
        .password = text_if_exists(u.has_password(), u.password()),
        .host = std::string{u.host()},
        .port = text_if_exists(u.has_port(), u.port()),
        .path = std::string{u.path()},
        .query = text_if_exists(u.has_query(), u.query()),
        .fragment = text_if_exists(u.has_fragment(), u.fragment())};
}

/// Whether `text` holds only bytes of `allowed` and valid "%XX".
inline auto valid(std::string_view text, const uripp::charset& allowed) -> bool {
    return uripp::validate(text, allowed).has_value();
}

inline auto decodes_to(std::string_view text, std::string_view bytes, bool plus_as_space = false) -> bool {
    const uripp::result<std::string> decoded = uripp::decode(text, {.plus_as_space = plus_as_space});
    return decoded.has_value() && *decoded == bytes;
}

/// The path that `path` becomes in a value with or without a scheme and an authority: `path` after the prefix that
/// the legality rules require.
inline auto prefixed(const uri_parts& parts, std::string_view path) -> std::string {
    return std::string{rfc_legality_prefix(parts.scheme.has_value(), parts.has_authority, path)} + std::string{path};
}

/// Whether `path` is some path p after its legality prefix, with `fits(p)`.
template <class Fits> auto prefixed_path_fits(const uri_parts& parts, std::string_view path, const Fits& fits) -> bool {
    for (const std::string_view prefix : {"", "/", "/.", "./"}) {
        if (path.starts_with(prefix)) {
            const std::string_view rest = path.substr(prefix.size());
            if (rfc_legality_prefix(parts.scheme.has_value(), parts.has_authority, rest) == prefix && fits(rest)) {
                return true;
            }
        }
    }
    return false;
}

inline constexpr unsigned modification_count = 32;

/// Runs the change `op`, which takes `arg`, on `u`; gives whether set_path_absolute changed the path, and true for
/// every other change that succeeds.
inline auto modify(uripp::uri& u, unsigned op, std::string_view arg) -> uripp::result<bool> {
    const auto done = [](const uripp::result<void>& r) -> uripp::result<bool> {
        if (!r) {
            return std::unexpected{r.error()};
        }
        return true;
    };
    const auto byte_at = [arg](std::size_t i) -> std::uint8_t {
        return i < arg.size() ? static_cast<std::uint8_t>(arg[i]) : std::uint8_t{0};
    };
    switch (op % modification_count) {
    case 0:
        return done(u.set_scheme(arg));
    case 1:
        u.remove_scheme();
        return true;
    case 2:
        u.remove_origin();
        return true;
    case 3:
        return done(u.set_authority(arg));
    case 4:
        u.remove_authority();
        return true;
    case 5:
        return done(u.set_userinfo(arg));
    case 6:
        return done(u.set_decoded_userinfo(arg));
    case 7:
        u.remove_userinfo();
        return true;
    case 8:
        return done(u.set_user(arg));
    case 9:
        return done(u.set_decoded_user(arg));
    case 10:
        return done(u.set_password(arg));
    case 11:
        return done(u.set_decoded_password(arg));
    case 12:
        u.remove_password();
        return true;
    case 13:
        return done(u.set_host(arg));
    case 14:
        return done(u.set_decoded_host(arg));
    case 15:
        return done(u.set_host_address(arg));
    case 16:
        return done(u.set_decoded_host_address(arg));
    case 17:
        return done(u.set_host_ipvfuture(arg));
    case 18:
        return done(u.set_host_ipv4(
            uripp::ipv4_address{std::array<std::uint8_t, 4>{byte_at(0), byte_at(1), byte_at(2), byte_at(3)}}));
    case 19: {
        std::array<std::uint8_t, 16> bytes{};
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            bytes[i] = byte_at(i);
        }
        return done(u.set_host_ipv6(uripp::ipv6_address{bytes}));
    }
    case 20:
        return done(u.set_port(arg));
    case 21:
        return done(u.set_port_number(static_cast<std::uint16_t>((byte_at(0) << 8U) | byte_at(1))));
    case 22:
        u.remove_port();
        return true;
    case 23:
        return done(u.set_path(arg));
    case 24:
        return done(u.set_decoded_path(arg));
    case 25:
        return u.set_path_absolute((byte_at(0) & 1U) != 0);
    case 26:
        return done(u.set_query(arg));
    case 27:
        return done(u.set_decoded_query(arg));
    case 28:
        u.remove_query();
        return true;
    case 29:
        return done(u.set_fragment(arg));
    case 30:
        return done(u.set_decoded_fragment(arg));
    default:
        u.remove_fragment();
        return true;
    }
}

/// What a change should do to a value: whether it fails; otherwise what it returns and the components it leaves. A
/// component that it sets in a decoded form is checked against the value after the change, and taken from it.
struct modification {
    bool fails{};
    /// Whether each component set in a decoded form decodes to what it was set to.
    bool reads_back{true};
    /// What set_path_absolute returns; true for the other changes.
    bool result{true};
    uri_parts expected{};
    /// The path before its legality prefix.
    std::string path{};
};

/// The expected outcome of the change `op` with `arg` on a value of `before`, which becomes `after`.
inline auto expected_modification(const uri_parts& before, const uri_parts& after, unsigned op, std::string_view arg)
    -> modification {
    modification m{.expected = before, .path = before.path};
    uri_parts& e = m.expected;
    const auto create_authority = [&e]() -> void {
        if (!e.has_authority) {
            e = uri_parts{
                .scheme = e.scheme, .has_authority = true, .path = e.path, .query = e.query, .fragment = e.fragment};
        }
    };
    const auto remove_authority = [&e]() -> void {
        e = uri_parts{.scheme = e.scheme, .path = e.path, .query = e.query, .fragment = e.fragment};
    };
    const auto set_userinfo = [&e](std::string_view userinfo) -> void {
        const std::size_t colon = userinfo.find(':');
        e.user = std::string{userinfo.substr(0, colon)};
        e.password =
            colon == std::string_view::npos ? std::nullopt : std::optional<std::string>{userinfo.substr(colon + 1)};
    };
    // A component set in a decoded form, as `actual` is after the change.
    const auto take_decoded = [&m](std::optional<std::string>& component, const std::optional<std::string>& actual,
                                  std::string_view bytes) -> void {
        m.reads_back = m.reads_back && actual.has_value() && decodes_to(*actual, bytes);
        component = actual;
    };
    const auto byte_at = [arg](std::size_t i) -> std::uint8_t {
        return i < arg.size() ? static_cast<std::uint8_t>(arg[i]) : std::uint8_t{0};
    };
    const auto set_host_name = [&m, &e, &after](std::string_view name, bool decoded) -> void {
        if (!decoded) {
            m.fails = !valid(name, uripp::host_name_chars);
            e.host = name;
            return;
        }
        m.fails = name.find_first_of(forbidden_in_decoded_host()) != std::string_view::npos;
        m.reads_back = decodes_to(after.host, name);
        e.host = after.host;
    };

    switch (op % modification_count) {
    case 0:
        m.fails = arg.empty() || !std::string_view{alpha}.contains(arg.front()) ||
            !std::ranges::all_of(arg, [](char c) -> bool { return uripp::scheme_chars.contains(c); });
        e.scheme = std::string{arg};
        break;
    case 1:
        e.scheme.reset();
        break;
    case 2:
        e.scheme.reset();
        remove_authority();
        break;
    case 3: {
        const uripp::result<uripp::authority_view> authority = uripp::parse_authority(arg);
        m.fails = !authority.has_value();
        if (authority) {
            create_authority();
            e.user = text_if_exists(authority->has_userinfo(), authority->user());
            e.password = text_if_exists(authority->has_password(), authority->password());
            e.host = authority->host();
            e.port = text_if_exists(authority->has_port(), authority->port());
        }
        break;
    }
    case 4:
        remove_authority();
        break;
    case 5:
        m.fails = !valid(arg, uripp::userinfo_chars);
        create_authority();
        set_userinfo(arg);
        break;
    case 6: {
        create_authority();
        const std::size_t colon = arg.find(':');
        take_decoded(e.user, after.user, arg.substr(0, colon));
        if (colon == std::string_view::npos) {
            e.password.reset();
        } else {
            take_decoded(e.password, after.password, arg.substr(colon + 1));
        }
        break;
    }
    case 7:
        e.user.reset();
        e.password.reset();
        break;
    case 8:
        m.fails = !valid(arg, uripp::user_chars);
        create_authority();
        e.user = std::string{arg};
        break;
    case 9:
        create_authority();
        take_decoded(e.user, after.user, arg);
        break;
    case 10:
        m.fails = !valid(arg, uripp::password_chars);
        create_authority();
        e.user = e.user.value_or("");
        e.password = std::string{arg};
        break;
    case 11:
        create_authority();
        e.user = e.user.value_or("");
        take_decoded(e.password, after.password, arg);
        break;
    case 12:
        e.password.reset();
        break;
    case 13: {
        const uripp::result<uripp::authority_view> host = uripp::parse_authority(arg);
        m.fails = !host || host->has_userinfo() || host->has_port() || host->host() != arg;
        create_authority();
        e.host = arg;
        break;
    }
    case 14:
        create_authority();
        set_host_name(arg, true);
        break;
    case 15:
    case 16:
        create_authority();
        if (uripp::parse_ipv6_address(arg)) {
            e.host = "[" + std::string{arg} + "]";
        } else if (uripp::parse_ipv4_address(arg)) {
            e.host = arg;
        } else {
            set_host_name(arg, op % modification_count == 16);
        }
        break;
    case 17: {
        const std::string literal = "[" + std::string{arg} + "]";
        const uripp::result<uripp::authority_view> host = uripp::parse_authority(literal);
        m.fails = !host || host->host_kind() != uripp::host_kind::ipvfuture || host->host() != literal;
        create_authority();
        e.host = literal;
        break;
    }
    case 18:
        create_authority();
        e.host = uripp::ipv4_address{std::array<std::uint8_t, 4>{byte_at(0), byte_at(1), byte_at(2), byte_at(3)}}
                     .to_string();
        break;
    case 19: {
        std::array<std::uint8_t, 16> bytes{};
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            bytes[i] = byte_at(i);
        }
        create_authority();
        e.host = "[" + uripp::ipv6_address{bytes}.to_string() + "]";
        break;
    }
    case 20:
        m.fails = !std::ranges::all_of(arg, [](char c) -> bool { return c >= '0' && c <= '9'; });
        create_authority();
        e.port = std::string{arg};
        break;
    case 21:
        create_authority();
        e.port = std::to_string((byte_at(0) << 8U) | byte_at(1));
        break;
    case 22:
        e.port.reset();
        break;
    case 23:
        m.fails = !valid(arg, uripp::path_chars);
        m.path = arg;
        break;
    case 24:
        break;
    case 25: {
        const bool absolute = (byte_at(0) & 1U) != 0;
        const bool is_absolute = before.path.starts_with('/');
        if (absolute && !is_absolute) {
            m.path = "/" + before.path;
        } else if (!absolute && is_absolute) {
            m.result = !before.has_authority || before.path == "/";
            m.path = m.result ? before.path.substr(1) : before.path;
        }
        break;
    }
    case 26:
        m.fails = !valid(arg, uripp::query_chars);
        e.query = std::string{arg};
        break;
    case 27:
        take_decoded(e.query, after.query, arg);
        break;
    case 28:
        e.query.reset();
        break;
    case 29:
        m.fails = !valid(arg, uripp::fragment_chars);
        e.fragment = std::string{arg};
        break;
    case 30:
        take_decoded(e.fragment, after.fragment, arg);
        break;
    default:
        e.fragment.reset();
        break;
    }

    if (op % modification_count == 24) {
        // The decoded path is checked once the expected scheme and authority are known.
        m.reads_back =
            prefixed_path_fits(e, after.path, [arg](std::string_view p) -> bool { return decodes_to(p, arg); });
        e.path = after.path;
    } else {
        e.path = prefixed(e, m.path);
    }
    return m;
}

/// The change `op` with `arg` on `u`: it fails exactly when its argument is invalid, and then leaves `u` unchanged;
/// otherwise it sets what it sets, reads back as set, and keeps every other component but the legality prefix of the
/// path. It gives the same text on a copy of `u` whose capacity is its length, so in place and into a new buffer.
inline auto modification_step_mismatch(uripp::uri& u, unsigned op, std::string_view arg) -> mismatch {
    const std::string before_text{u.text()};
    const uri_parts before = parts_of(u);
    uripp::uri tight{u.view()};
    const uripp::result<bool> changed = modify(u, op, arg);
    const uripp::result<bool> tight_changed = modify(tight, op, arg);
    const std::string what = "change " + std::to_string(op % modification_count) + " with \"" + std::string{arg} +
        "\" on \"" + before_text + "\" giving \"" + std::string{u.text()} + "\"";
    if (changed != tight_changed || u.text() != tight.text() || !consistent(u)) {
        return broken("a change differs in place and into a new buffer, or leaves an inconsistent value", what);
    }
    const uri_parts after = parts_of(u);
    const modification m = expected_modification(before, after, op, arg);
    if (!changed) {
        if (!m.fails) {
            return broken("a change with a valid argument fails", what);
        }
        return u.text() == before_text ? mismatch{} : broken("a change that fails changes the value", what);
    }
    if (m.fails) {
        return broken("a change with an invalid argument succeeds", what);
    }
    if (!m.reads_back) {
        return broken("a component set in a decoded form does not decode to what it was set to", what);
    }
    if (*changed != m.result || after != m.expected) {
        return broken("a change does not set what it sets, or changes another component", what);
    }
    return std::nullopt;
}

/// A fuzz input of changes: the starting text, or the empty value when it does not parse; then each change as a
/// byte that chooses it and the text of its argument.
inline auto modification_mismatch(std::string_view input) -> mismatch {
    input_reader in{input};
    uripp::result<uripp::uri> start = uripp::uri::parse(in.text());
    uripp::uri u = start ? std::move(*start) : uripp::uri{};
    while (!in.empty()) {
        const std::uint8_t op = in.byte();
        if (mismatch m = modification_step_mismatch(u, op, in.text())) {
            return m;
        }
    }
    return std::nullopt;
}

// Editing segments and parameters.

/// An edit of the segments or the parameters as a fuzz input gives it: its kind; whether it is the decoded form, or
/// the other edit of its kind; two positions, i not after j; and a group of keys with values, whose keys are the
/// segments of a segment edit, and whose first is the one segment or parameter of an edit that takes one.
struct edit_args {
    unsigned kind{};
    bool variant{};
    std::size_t i{};
    std::size_t j{};
    std::vector<std::pair<std::string, std::optional<std::string>>> group{};
};

/// Reads an edit, the byte `op` already read, for a path or a query of `size` elements: a byte for each position, a
/// byte for the size of the group, and for each element of the group a byte whose lowest bit says whether it has a
/// value, its key and its value.
inline auto read_edit(input_reader& in, std::uint8_t op, std::size_t size, unsigned kinds) -> edit_args {
    edit_args e{.kind = static_cast<unsigned>(op >> 2U) % kinds, .variant = ((op >> 1U) & 1U) != 0};
    e.i = in.byte() % (size + 1);
    e.j = e.i + (in.byte() % (size + 1 - e.i));
    const unsigned n = in.byte() % 4U;
    for (unsigned c = 0; c < n; ++c) {
        const bool has_value = (in.byte() & 1U) != 0;
        std::string key{in.text()};
        std::optional<std::string> value;
        if (has_value) {
            value = std::string{in.text()};
        }
        e.group.emplace_back(std::move(key), std::move(value));
    }
    return e;
}

inline auto edit_description(std::string_view what, const edit_args& e, std::string_view before, std::string_view after)
    -> std::string {
    std::string group;
    for (const auto& [key, value] : e.group) {
        group += " \"" + key + (value ? "\"=\"" + *value : std::string{}) + "\"";
    }
    return std::string{what} + " " + std::to_string(e.kind) + (e.variant ? "'" : "") + " at " + std::to_string(e.i) +
        ".." + std::to_string(e.j) + " with" + group + " on \"" + std::string{before} + "\" giving \"" +
        std::string{after} + "\"";
}

/// What an edit did: its error, the position of the iterator it returned, and the count it returned.
struct edit_outcome {
    std::optional<uripp::error> failed{};
    std::optional<std::size_t> at{};
    std::size_t count{};

    friend auto operator==(const edit_outcome&, const edit_outcome&) -> bool = default;
};

/// The position that an edit should return: the element at `index` in `size` elements; end() at or past the end.
inline auto position(std::size_t index, std::size_t size) -> std::optional<std::size_t> {
    return index < size ? std::optional<std::size_t>{index} : std::nullopt;
}

inline constexpr std::size_t at_end = static_cast<std::size_t>(-1);

/// The segments of a path as their original text, and the decoded form that an edit gave those it wrote in one.
struct segment_list {
    bool absolute{};
    std::vector<std::string> raw{};
    std::vector<std::optional<std::string>> decoded{};
};

inline auto segment_list_of(const uripp::uri& u) -> segment_list {
    const uripp::segments_view segments = u.segments();
    segment_list list{.absolute = segments.is_absolute()};
    for (const std::string_view s : segments) {
        list.raw.emplace_back(s);
        list.decoded.emplace_back();
    }
    return list;
}

inline constexpr unsigned segment_edit_kinds = 8;

inline auto edit_segments(uripp::uri& u, const edit_args& e) -> edit_outcome {
    uripp::segments_ref segments = u.segments();
    const std::size_t size = segments.size();
    const auto it = [&segments](std::size_t n) -> uripp::segments_ref::iterator {
        return std::next(segments.begin(), static_cast<std::ptrdiff_t>(n));
    };
    const auto at = [&segments](const uripp::result<uripp::segments_ref::iterator>& r) -> edit_outcome {
        if (!r) {
            return edit_outcome{.failed = r.error()};
        }
        return edit_outcome{.at = index_of(segments, *r)};
    };
    std::vector<std::string> group;
    group.reserve(e.group.size());
    for (const auto& element : e.group) {
        group.push_back(element.first);
    }
    const std::string_view one = group.empty() ? std::string_view{} : std::string_view{group.front()};
    const std::size_t element = size == 0 ? 0 : std::min(e.i, size - 1);
    const bool decoded = e.variant;
    switch (e.kind) {
    case 0:
        return at(decoded ? segments.insert_decoded(it(e.i), one) : segments.insert(it(e.i), one));
    case 1:
        return at(decoded ? segments.insert_decoded(it(e.i), group) : segments.insert(it(e.i), group));
    case 2:
        if (size == 0) {
            return edit_outcome{};
        }
        return at(decoded ? segments.replace_decoded(it(element), one) : segments.replace(it(element), one));
    case 3:
        return at(
            decoded ? segments.replace_decoded(it(e.i), it(e.j), group) : segments.replace(it(e.i), it(e.j), group));
    case 4:
        return edit_outcome{.failed = error_of(decoded ? segments.assign_decoded(group) : segments.assign(group))};
    case 5:
        return edit_outcome{.failed = error_of(decoded ? segments.push_back_decoded(one) : segments.push_back(one))};
    case 6:
        if (size == 0) {
            return edit_outcome{};
        }
        if (e.variant) {
            segments.pop_back();
            return edit_outcome{};
        }
        return edit_outcome{.at = index_of(segments, segments.erase(it(element)))};
    default:
        if (e.variant) {
            segments.clear();
            return edit_outcome{};
        }
        return edit_outcome{.at = index_of(segments, segments.erase(it(e.i), it(e.j)))};
    }
}

/// What a segment edit should do: whether it fails, or is skipped for want of a segment; otherwise the segments it
/// leaves, before any prefix, and the index of the segment that its iterator points to.
struct segment_edit_expectation {
    bool fails{};
    bool skipped{};
    segment_list list{};
    bool returns_iterator{};
    std::size_t focus{at_end};
};

inline auto expected_segment_edit(segment_list list, const edit_args& e) -> segment_edit_expectation {
    segment_edit_expectation x;
    // The segments that the edit writes: one for an edit of one segment, which is empty without a group; the group
    // for an edit of a group; none for an erasure.
    std::vector<std::string> written;
    if (e.kind == 0 || e.kind == 2 || e.kind == 5) {
        written.push_back(e.group.empty() ? std::string{} : e.group.front().first);
    } else if (e.kind == 1 || e.kind == 3 || e.kind == 4) {
        for (const auto& element : e.group) {
            written.push_back(element.first);
        }
    }
    const bool decoded = e.variant && e.kind < 6;
    std::vector<std::string> raw;
    std::vector<std::optional<std::string>> decodes;
    for (const std::string& segment : written) {
        x.fails = x.fails || (!decoded && !valid(segment, uripp::segment_chars));
        raw.push_back(decoded ? uripp::encode(segment, uripp::segment_chars) : segment);
        decodes.push_back(decoded ? std::optional<std::string>{segment} : std::nullopt);
    }
    const std::size_t size = list.raw.size();
    const auto offset = [](std::size_t n) -> std::ptrdiff_t { return static_cast<std::ptrdiff_t>(n); };
    const auto insert = [&list, &offset, &raw, &decodes](std::size_t at) -> void {
        list.raw.insert(list.raw.begin() + offset(at), raw.begin(), raw.end());
        list.decoded.insert(list.decoded.begin() + offset(at), decodes.begin(), decodes.end());
    };
    const auto erase = [&list, &offset](std::size_t from, std::size_t to) -> void {
        list.raw.erase(list.raw.begin() + offset(from), list.raw.begin() + offset(to));
        list.decoded.erase(list.decoded.begin() + offset(from), list.decoded.begin() + offset(to));
    };
    const std::size_t element = size == 0 ? 0 : std::min(e.i, size - 1);
    x.returns_iterator = true;
    switch (e.kind) {
    case 0:
    case 1:
        insert(e.i);
        x.focus = e.i;
        break;
    case 2:
        x.skipped = size == 0;
        if (!x.skipped) {
            erase(element, element + 1);
            insert(element);
            x.focus = element;
        }
        break;
    case 3:
        if (e.i == e.j) {
            insert(e.i);
            x.focus = e.i;
        } else {
            erase(e.i, e.j);
            insert(e.i);
            x.focus = raw.empty() && e.j == size ? at_end : e.i;
        }
        break;
    case 4:
        list.raw = raw;
        list.decoded = decodes;
        x.returns_iterator = false;
        break;
    case 5:
        insert(size);
        x.returns_iterator = false;
        break;
    case 6:
        x.skipped = size == 0;
        if (!x.skipped && e.variant) {
            erase(size - 1, size);
            x.returns_iterator = false;
        } else if (!x.skipped) {
            erase(element, element + 1);
            x.focus = element + 1 == size ? at_end : element;
        }
        break;
    default:
        if (e.variant) {
            erase(0, size);
            x.returns_iterator = false;
        } else if (e.i == e.j) {
            x.focus = e.j;
        } else {
            erase(e.i, e.j);
            x.focus = e.j == size ? at_end : e.i;
        }
        break;
    }
    x.list = std::move(list);
    return x;
}

inline auto joined_segments(const segment_list& list) -> std::string {
    std::string path = list.absolute ? "/" : "";
    for (std::size_t i = 0; i < list.raw.size(); ++i) {
        path += i == 0 ? "" : "/";
        path += list.raw[i];
    }
    return path;
}

/// The segment edit `e` on `u`: it fails exactly when a segment in the original form is invalid, and then leaves `u`
/// unchanged; otherwise the path is the segments that it leaves, joined, after the "./" or "/" that keeps a relative
/// path relative and the legality prefix; a segment written in a decoded form decodes to it; it returns the iterator
/// to the segment where the edit was; and it keeps the other components.
inline auto segment_edit_mismatch(uripp::uri& u, const edit_args& e) -> mismatch {
    const std::string before_text{u.text()};
    const uri_parts before = parts_of(u);
    const segment_list list = segment_list_of(u);
    uripp::uri tight{u.view()};
    const edit_outcome outcome = edit_segments(u, e);
    const edit_outcome tight_outcome = edit_segments(tight, e);
    const std::string what = edit_description("segment edit", e, before_text, u.text());
    if (outcome != tight_outcome || u.text() != tight.text() || !consistent(u)) {
        return broken("an edit differs in place and into a new buffer, or leaves an inconsistent value", what);
    }
    const segment_edit_expectation x = expected_segment_edit(list, e);
    if (x.skipped) {
        return std::nullopt;
    }
    if (outcome.failed) {
        if (!x.fails) {
            return broken("an edit with valid segments fails", what);
        }
        return u.text() == before_text ? mismatch{} : broken("an edit that fails changes the value", what);
    }
    if (x.fails) {
        return broken("an edit with an invalid segment succeeds", what);
    }
    const std::string path = joined_segments(x.list);
    const std::string_view prefix = !x.list.absolute && path.starts_with('/')
        ? (before.has_authority ? "/" : "./")
        : rfc_legality_prefix(before.scheme.has_value(), before.has_authority, path);
    uri_parts expected = before;
    expected.path = std::string{prefix} + path;
    if (parts_of(u) != expected) {
        return broken("an edit does not leave the segments it should, or changes another component", what);
    }
    const std::size_t added = prefix.contains('.') ? 1 : 0;
    const segment_list after = segment_list_of(u);
    if (after.raw.size() == x.list.raw.size() + added) {
        for (std::size_t i = 0; i < x.list.raw.size(); ++i) {
            const std::optional<std::string>& bytes = x.list.decoded[i];
            if (bytes && !decodes_to(after.raw[i + added], *bytes)) {
                return broken("a segment written in a decoded form does not decode to it", what);
            }
        }
    }
    const std::optional<std::size_t> at =
        x.focus == at_end ? after.raw.size() : std::min(x.focus + added, after.raw.size());
    if (outcome.at != (x.returns_iterator ? at : std::nullopt)) {
        return broken("an edit returns an iterator to another segment", what);
    }
    return std::nullopt;
}

/// A parameter of a query: the separator before it, which the first has none of; its original text; and the decoded
/// key and value that an edit gave it when it wrote it in a decoded form.
struct param_entry {
    char separator{'&'};
    std::string raw{};
    std::optional<std::pair<std::string, std::optional<std::string>>> decoded{};
};

inline auto param_entries_of(const uripp::uri& u, const uripp::query_rules& rules) -> std::vector<param_entry> {
    std::vector<param_entry> entries;
    const std::string_view query = u.query();
    for (const uripp::param_view& p : u.params(rules)) {
        const std::size_t at = offset_in(query, p.text());
        entries.push_back({.separator = at == 0 ? '&' : query[at - 1], .raw = std::string{p.text()}});
    }
    return entries;
}

inline auto joined_params(const std::vector<param_entry>& entries) -> std::string {
    std::string query;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i > 0) {
            query += entries[i].separator;
        }
        query += entries[i].raw;
    }
    return query;
}

inline constexpr unsigned param_edit_kinds = 12;

inline auto edit_params(uripp::uri& u, const uripp::query_rules& rules, const edit_args& e) -> edit_outcome {
    uripp::params_ref params = u.params(rules);
    const std::size_t size = params.size();
    const auto it = [&params](std::size_t n) -> uripp::params_ref::iterator {
        return std::next(params.begin(), static_cast<std::ptrdiff_t>(n));
    };
    const auto at = [&params](const uripp::result<uripp::params_ref::iterator>& r) -> edit_outcome {
        if (!r) {
            return edit_outcome{.failed = r.error()};
        }
        return edit_outcome{.at = index_of(params, *r)};
    };
    const std::string_view key = e.group.empty() ? std::string_view{} : std::string_view{e.group.front().first};
    const std::optional<std::string_view> value = e.group.empty() || !e.group.front().second
        ? std::nullopt
        : std::optional<std::string_view>{*e.group.front().second};
    const std::size_t element = size == 0 ? 0 : std::min(e.i, size - 1);
    const bool decoded = e.variant;
    switch (e.kind) {
    case 0:
        return at(decoded ? params.append_decoded(key, value) : params.append(key, value));
    case 1:
        return at(decoded ? params.append_decoded(e.group) : params.append(e.group));
    case 2:
        return at(decoded ? params.insert_decoded(it(e.i), key, value) : params.insert(it(e.i), key, value));
    case 3:
        return at(decoded ? params.insert_decoded(it(e.i), e.group) : params.insert(it(e.i), e.group));
    case 4:
        if (size == 0) {
            return edit_outcome{};
        }
        return at(decoded ? params.replace_decoded(it(element), key, value) : params.replace(it(element), key, value));
    case 5:
        return at(
            decoded ? params.replace_decoded(it(e.i), it(e.j), e.group) : params.replace(it(e.i), it(e.j), e.group));
    case 6:
        return edit_outcome{.failed = error_of(decoded ? params.assign_decoded(e.group) : params.assign(e.group))};
    case 7:
        if (size == 0) {
            return edit_outcome{};
        }
        return edit_outcome{.at = index_of(params, e.variant ? params.erase(it(element)) : params.unset(it(element)))};
    case 8:
        if (size == 0) {
            return edit_outcome{};
        }
        return at(decoded ? params.set_decoded(it(element), value.value_or(""))
                          : params.set(it(element), value.value_or("")));
    case 9:
        if (e.variant) {
            params.clear();
            return edit_outcome{};
        }
        return edit_outcome{.at = index_of(params, params.erase(it(e.i), it(e.j)))};
    case 10:
        return edit_outcome{.count = params.erase(key)};
    default:
        return at(decoded ? params.set_decoded(key, value) : params.set(key, value));
    }
}

/// What a parameter edit should do: whether it fails, or is skipped for want of a parameter; otherwise the parameters
/// it leaves, whether a query is left, the index of the parameter that its iterator points to, and the count it
/// returns.
struct param_edit_expectation {
    bool fails{};
    bool skipped{};
    std::vector<param_entry> entries{};
    bool has_query{};
    bool returns_iterator{};
    std::size_t focus{at_end};
    std::size_t count{};
};

inline auto expected_param_edit(std::vector<param_entry> entries, bool had_query, const uripp::query_rules& rules,
    const edit_args& e) -> param_edit_expectation {
    param_edit_expectation x;
    const uripp::charset separators{rules.semicolon_separator ? "&;" : "&"};
    const uripp::charset key_chars = uripp::query_chars - separators - uripp::charset{"="};
    const uripp::charset value_chars = uripp::query_chars - separators;
    const uripp::charset encoded_chars =
        rules.semicolon_separator ? uripp::param_chars - uripp::charset{";"} : uripp::param_chars;
    const uripp::encode_options options{.space_as_plus = rules.plus_as_space};
    const auto raw_key = [&x, &key_chars](std::string_view key) -> std::string {
        x.fails = x.fails || !valid(key, key_chars);
        return std::string{key};
    };
    const auto raw_value = [&x, &value_chars](std::string_view value) -> std::string {
        x.fails = x.fails || !valid(value, value_chars);
        return std::string{value};
    };
    const auto encoded = [&encoded_chars, &options](std::string_view bytes) -> std::string {
        return uripp::encode(bytes, encoded_chars, options);
    };
    const bool decoded = e.variant;
    const auto entry_of = [&](const std::string& key, const std::optional<std::string>& value) -> param_entry {
        if (decoded) {
            return param_entry{.raw = encoded(key) + (value ? "=" + encoded(*value) : std::string{}),
                .decoded = std::pair{key, value}};
        }
        std::string raw = raw_key(key);
        if (value) {
            raw += "=" + raw_value(*value);
        }
        return param_entry{.raw = std::move(raw)};
    };
    // The parameters that the edit writes: the group for an edit of a group; one for an edit of one parameter, which
    // is the empty key without a group.
    std::vector<param_entry> group;
    if (e.kind == 1 || e.kind == 3 || e.kind == 5 || e.kind == 6) {
        for (const auto& [key, value] : e.group) {
            group.push_back(entry_of(key, value));
        }
    }
    std::vector<param_entry> one;
    if (e.kind == 0 || e.kind == 2 || e.kind == 4) {
        one.push_back(
            e.group.empty() ? entry_of("", std::nullopt) : entry_of(e.group.front().first, e.group.front().second));
    }

    const std::size_t size = entries.size();
    const auto offset = [](std::size_t n) -> std::ptrdiff_t { return static_cast<std::ptrdiff_t>(n); };
    const auto insert = [&entries, &offset](std::size_t at, std::vector<param_entry> added) -> void {
        if (added.empty()) {
            return;
        }
        if (at < entries.size()) {
            added.front().separator = entries[at].separator;
            entries[at].separator = '&';
        }
        entries.insert(entries.begin() + offset(at), added.begin(), added.end());
    };
    const auto erase = [&entries, &offset](std::size_t from, std::size_t to) -> void {
        if (to < entries.size()) {
            entries[to].separator = entries[from].separator;
        }
        entries.erase(entries.begin() + offset(from), entries.begin() + offset(to));
    };
    const auto replace = [&entries, &offset](std::size_t from, std::size_t to, std::vector<param_entry> added) -> void {
        added.front().separator = entries[from].separator;
        entries.erase(entries.begin() + offset(from), entries.begin() + offset(to));
        entries.insert(entries.begin() + offset(from), added.begin(), added.end());
    };
    const auto key_text = [](const param_entry& p) -> std::string { return p.raw.substr(0, p.raw.find('=')); };
    const auto folded = [&rules](std::string key) -> std::string {
        return rules.case_insensitive_keys ? ascii_lowercase(std::move(key)) : key;
    };
    const auto matches = [&](std::string_view key) -> std::vector<std::size_t> {
        std::vector<std::size_t> found;
        for (std::size_t n = 0; n < entries.size(); ++n) {
            const std::string decoded_key =
                uripp::decode(key_text(entries[n]), {.plus_as_space = rules.plus_as_space}).value_or("");
            if (folded(decoded_key) == folded(std::string{key})) {
                found.push_back(n);
            }
        }
        return found;
    };
    const std::size_t element = size == 0 ? 0 : std::min(e.i, size - 1);

    // Whether the edit leaves the query as it is, and whether it deletes, so that a query it empties goes.
    bool unchanged = false;
    bool deletes = false;
    x.returns_iterator = true;
    switch (e.kind) {
    case 0:
        insert(size, one);
        x.focus = size;
        break;
    case 1:
        unchanged = group.empty();
        insert(size, group);
        x.focus = group.empty() ? at_end : size;
        break;
    case 2:
        insert(e.i, one);
        x.focus = e.i;
        break;
    case 3:
        unchanged = group.empty();
        insert(e.i, group);
        x.focus = e.i;
        break;
    case 4:
        x.skipped = size == 0;
        if (!x.skipped) {
            replace(element, element + 1, one);
            x.focus = element;
        }
        break;
    case 5:
        if (e.i == e.j) {
            unchanged = group.empty();
            insert(e.i, group);
            x.focus = e.i;
        } else if (group.empty()) {
            deletes = true;
            erase(e.i, e.j);
            x.focus = e.j == size ? at_end : e.i;
        } else {
            replace(e.i, e.j, group);
            x.focus = e.i;
        }
        break;
    case 6:
        deletes = group.empty();
        entries = group;
        x.returns_iterator = false;
        break;
    case 7:
        x.skipped = size == 0;
        if (!x.skipped && e.variant) {
            deletes = true;
            erase(element, element + 1);
            x.focus = element + 1 == size ? at_end : element;
        } else if (!x.skipped) {
            unchanged = !entries[element].raw.contains('=');
            entries[element].raw = key_text(entries[element]);
            x.focus = element;
        }
        break;
    case 8:
        x.skipped = size == 0;
        if (!x.skipped) {
            const std::string value = e.group.empty() ? std::string{} : e.group.front().second.value_or("");
            entries[element].raw = key_text(entries[element]) + "=" + (decoded ? encoded(value) : raw_value(value));
            x.focus = element;
        }
        break;
    case 9:
        if (e.variant) {
            deletes = true;
            entries.clear();
            x.returns_iterator = false;
        } else if (e.i == e.j) {
            unchanged = true;
            x.focus = e.j;
        } else {
            deletes = true;
            erase(e.i, e.j);
            x.focus = e.j == size ? at_end : e.i;
        }
        break;
    case 10: {
        const std::vector<std::size_t> found = matches(e.group.empty() ? "" : e.group.front().first);
        for (const std::size_t n : found | std::views::reverse) {
            erase(n, n + 1);
        }
        x.count = found.size();
        unchanged = found.empty();
        deletes = true;
        x.returns_iterator = false;
        break;
    }
    default: {
        const std::string key = e.group.empty() ? std::string{} : e.group.front().first;
        const std::optional<std::string> value = e.group.empty() ? std::nullopt : e.group.front().second;
        const std::optional<std::string> value_text =
            value ? std::optional<std::string>{decoded ? encoded(*value) : raw_value(*value)} : std::nullopt;
        const std::vector<std::size_t> found = matches(key);
        if (found.empty()) {
            insert(size,
                {param_entry{.raw = encoded(key) + (value_text ? "=" + *value_text : std::string{}),
                    .decoded = decoded ? std::optional{std::pair{key, value}} : std::nullopt}});
            x.focus = size;
        } else {
            entries[found.front()].raw =
                key_text(entries[found.front()]) + (value_text ? "=" + *value_text : std::string{});
            for (auto n = found.rbegin(); std::next(n) != found.rend(); ++n) {
                erase(*n, *n + 1);
            }
            x.focus = found.front();
        }
        break;
    }
    }
    const bool empty = entries.empty() || (entries.size() == 1 && entries.front().raw.empty());
    x.has_query = unchanged ? had_query : !(empty && deletes);
    x.entries = std::move(entries);
    return x;
}

/// The parameter edit `e` on `u`: it fails exactly when a key or a value in the original form is invalid, and then
/// leaves `u` unchanged; otherwise the query is the parameters it leaves, each with its separator, and is removed when
/// a deletion empties it; a parameter written in a decoded form decodes to it; it returns the iterator to the parameter
/// where the edit was, or the count of the parameters it erased; and it keeps the other components.
inline auto param_edit_mismatch(uripp::uri& u, const uripp::query_rules& rules, const edit_args& e) -> mismatch {
    const std::string before_text{u.text()};
    const uri_parts before = parts_of(u);
    const std::vector<param_entry> entries = param_entries_of(u, rules);
    uripp::uri tight{u.view()};
    const edit_outcome outcome = edit_params(u, rules, e);
    const edit_outcome tight_outcome = edit_params(tight, rules, e);
    const std::string what = edit_description("parameter edit", e, before_text, u.text());
    if (outcome != tight_outcome || u.text() != tight.text() || !consistent(u)) {
        return broken("an edit differs in place and into a new buffer, or leaves an inconsistent value", what);
    }
    const param_edit_expectation x = expected_param_edit(entries, before.query.has_value(), rules, e);
    if (x.skipped) {
        return std::nullopt;
    }
    if (outcome.failed) {
        if (!x.fails) {
            return broken("an edit with valid parameters fails", what);
        }
        return u.text() == before_text ? mismatch{} : broken("an edit that fails changes the value", what);
    }
    if (x.fails) {
        return broken("an edit with an invalid key or value succeeds", what);
    }
    uri_parts expected = before;
    expected.query = x.has_query ? std::optional<std::string>{joined_params(x.entries)} : std::nullopt;
    if (parts_of(u) != expected) {
        return broken("an edit does not leave the parameters it should, or changes another component", what);
    }
    const std::vector<uripp::param_view> after{u.params(rules).begin(), u.params(rules).end()};
    if (after.size() == x.entries.size()) {
        for (std::size_t i = 0; i < after.size(); ++i) {
            const auto& bytes = x.entries[i].decoded;
            if (bytes &&
                (after[i].decoded_key() != bytes->first || after[i].has_value() != bytes->second.has_value() ||
                    after[i].decoded_value() != bytes->second.value_or(""))) {
                return broken("a parameter written in a decoded form does not decode to it", what);
            }
        }
    }
    const std::optional<std::size_t> at = x.focus == at_end ? after.size() : std::min(x.focus, after.size());
    if (outcome.at != (x.returns_iterator ? at : std::nullopt) || outcome.count != x.count) {
        return broken("an edit returns an iterator to another parameter, or another count", what);
    }
    return std::nullopt;
}

/// The edits on a fuzz input: the low three bits of the first byte select the query rules; then come the starting
/// text, or the empty value when it does not parse, and each edit as a byte that chooses it, whose lowest bit chooses
/// the segments or the parameters, followed by what read_edit reads.
inline auto edit_mismatch(std::string_view input) -> mismatch {
    input_reader in{input};
    const uripp::query_rules rules = rules_of(in.byte());
    uripp::result<uripp::uri> start = uripp::uri::parse(in.text());
    uripp::uri u = start ? std::move(*start) : uripp::uri{};
    while (!in.empty()) {
        const std::uint8_t op = in.byte();
        if ((op & 1U) == 0) {
            const edit_args e = read_edit(in, op, u.segments().size(), segment_edit_kinds);
            if (mismatch m = segment_edit_mismatch(u, e)) {
                return m;
            }
        } else {
            const edit_args e = read_edit(in, op, u.params(rules).size(), param_edit_kinds);
            if (mismatch m = param_edit_mismatch(u, rules, e)) {
                return m;
            }
        }
    }
    return std::nullopt;
}

// Resolution of references.

/// The base URI of the examples of RFC 3986 section 5.4.
inline constexpr std::string_view rfc_example_base = "http://a/b/c/d;p?q";

/// `ref` resolved against `base`, from views and from values alike: the result of the reference implementation, and
/// a consistent value; base_not_uri when the base has no scheme. Nothing is checked when either does not parse.
/// `resolved`, when given, receives the result of a resolution that agrees.
inline auto resolution_mismatch(std::string_view base, std::string_view ref, uripp::uri* resolved = nullptr)
    -> mismatch {
    const uripp::result<uripp::uri_view> b = uripp::parse(base);
    const uripp::result<uripp::uri_view> r = uripp::parse(ref);
    if (!b || !r) {
        return std::nullopt;
    }
    const uripp::result<uripp::uri> from_views = uripp::resolve(*b, *r);
    const uripp::result<uripp::uri> from_values = uripp::resolve(uripp::uri{*b}, uripp::uri{*r});
    const std::string what = std::string{ref} + "\" against \"" + std::string{base};
    if (error_of(from_views) != error_of(from_values) ||
        (from_views && from_values && from_views->text() != from_values->text())) {
        return broken("resolving views and values differ", what);
    }
    if (!b->has_scheme()) {
        return error_of(from_views) == uripp::error::base_not_uri ? mismatch{}
                                                                  : broken("a base without a scheme resolves", what);
    }
    if (!from_views || from_views->text() != resolve_by_rfc(base, ref) || !consistent(*from_views)) {
        return broken("resolution differs from RFC 3986", what);
    }
    if (resolved != nullptr) {
        *resolved = *from_views;
    }
    return std::nullopt;
}

/// A fuzz input of a base and a reference: the base up to the first '\n' and the reference after it; without '\n',
/// the base of the examples of RFC 3986 and the whole input as the reference.
inline auto resolve_input_mismatch(std::string_view input) -> mismatch {
    const std::size_t newline = input.find('\n');
    if (newline == std::string_view::npos) {
        return resolution_mismatch(rfc_example_base, input);
    }
    return resolution_mismatch(input.substr(0, newline), input.substr(newline + 1));
}

// Normalization and equivalence.

/// The steps as nine digits, the first step first.
inline auto steps_digits(const uripp::normalize_steps& steps) -> std::string {
    std::string digits;
    for (const bool step : {steps.lowercase_scheme, steps.decode_unreserved, steps.uppercase_percent_encoding,
             steps.lowercase_host, steps.canonical_ipv6, steps.remove_dot_segments, steps.empty_path_as_slash,
             steps.remove_empty_port, steps.remove_default_port}) {
        digits += step ? '1' : '0';
    }
    return digits;
}

/// `text`, which must parse, normalized by `steps` from a view, from a value and in place: the text of the reference
/// implementation, in a consistent value, which normalizing again leaves as it is, and equivalent to `text`.
inline auto normalization_mismatch(std::string_view text, const uripp::normalize_steps& steps) -> mismatch {
    const uripp::result<uripp::uri_view> view = uripp::parse(text);
    if (!view) {
        return std::nullopt;
    }
    const std::string what = std::string{text} + "\" by the steps \"" + steps_digits(steps);
    const uripp::result<uripp::uri> once = uripp::normalize(*view, steps);
    if (!once || once->text() != normalize_by_rfc(text, steps) || !consistent(*once)) {
        return broken("normalization differs from RFC 3986", what);
    }
    const uripp::result<uripp::uri> from_value = uripp::normalize(uripp::uri{*view}, steps);
    if (!from_value || from_value->text() != once->text()) {
        return broken("normalizing a view and a value differ", what);
    }
    const uripp::result<uripp::uri> twice = uripp::normalize(*once, steps);
    if (!twice || twice->text() != once->text()) {
        return broken("normalizing again changes the result", what);
    }
    uripp::uri in_place{*view};
    if (!uripp::normalize_in_place(in_place, steps) || in_place.text() != once->text() || !consistent(in_place)) {
        return broken("normalizing in place gives another text", what);
    }
    if (!uripp::normalized_equals(*view, *once, steps)) {
        return broken("a reference is not equivalent to its normalized form", what);
    }
    return std::nullopt;
}

/// The components of a URI reference that a change can rewrite.
enum class uri_part : std::uint8_t { scheme, userinfo, host, port, path, query, fragment };

/// The text of `u` with each component that it has replaced by change(part, original), and with `added_port` when it
/// has an authority but no port.
template <class Change>
auto rebuilt(const uripp::uri_view& u, const Change& change,
    const std::optional<std::string>& added_port = std::nullopt) -> std::string {
    std::string text;
    if (u.has_scheme()) {
        text += change(uri_part::scheme, u.scheme()) + ":";
    }
    if (u.has_authority()) {
        text += "//";
        if (u.has_userinfo()) {
            text += change(uri_part::userinfo, u.userinfo()) + "@";
        }
        text += change(uri_part::host, u.host());
        if (u.has_port()) {
            text += ":" + change(uri_part::port, u.port());
        } else if (added_port) {
            text += ":" + *added_port;
        }
    }
    text += change(uri_part::path, u.path());
    if (u.has_query()) {
        text += "?" + change(uri_part::query, u.query());
    }
    if (u.has_fragment()) {
        text += "#" + change(uri_part::fragment, u.fragment());
    }
    return text;
}

inline auto unchanged(uri_part /*p*/, std::string_view original) -> std::string { return std::string{original}; }

inline auto flip_case(char c) -> char {
    if (c >= 'a' && c <= 'z') {
        return static_cast<char>(c - 'a' + 'A');
    }
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

/// `text` with each of "a.~-" written as "%XX", and the digits of each other "%XX" flipped in case.
inline auto encoded_and_flipped(std::string_view text) -> std::string {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (rfc_percent_at(text, i)) {
            out += '%';
            out += flip_case(text[i + 1]);
            out += flip_case(text[i + 2]);
            i += 2;
        } else if (std::string_view{"a.~-"}.contains(text[i])) {
            out += percent_encoded(text[i], text[i] == 'a');
        } else {
            out += text[i];
        }
    }
    return out;
}

/// Changes that keep a URI reference equivalent to itself under the syntax-based steps.
inline auto syntax_equivalents(const uripp::uri_view& u) -> std::vector<std::string> {
    std::vector<std::string> texts;
    // Unreserved bytes as "%XX", and the case of the hexadecimal digits.
    texts.push_back(rebuilt(u, [](uri_part p, std::string_view original) -> std::string {
        return p == uri_part::scheme || p == uri_part::port ? std::string{original} : encoded_and_flipped(original);
    }));
    // Each "%XX" of an unreserved byte decoded, and the hexadecimal digits of the others in uppercase.
    texts.push_back(rebuilt(u, [](uri_part p, std::string_view original) -> std::string {
        if (p == uri_part::scheme || p == uri_part::port) {
            return std::string{original};
        }
        return rfc_change_case(rfc_decode_unreserved(original), false);
    }));
    // The scheme and the host in uppercase.
    texts.push_back(rebuilt(u, [](uri_part p, std::string_view original) -> std::string {
        std::string out{original};
        if (p == uri_part::scheme || p == uri_part::host) {
            for (char& c : out) {
                c = c >= 'a' && c <= 'z' ? flip_case(c) : c;
            }
        }
        return out;
    }));
    // A dot segment at the start of a path that starts with '/'.
    if (u.path().starts_with('/')) {
        texts.push_back(rebuilt(u, [](uri_part p, std::string_view original) -> std::string {
            return p == uri_part::path ? "/." + std::string{original} : std::string{original};
        }));
    }
    return texts;
}

/// Changes that keep a URI reference equivalent to itself under the scheme-based steps only.
inline auto scheme_equivalents(const uripp::uri_view& u) -> std::vector<std::string> {
    std::vector<std::string> texts;
    if (!u.has_authority()) {
        return texts;
    }
    const std::optional<uripp::scheme_info> entry =
        u.has_scheme() ? uripp::builtin_scheme(u.scheme()) : std::optional<uripp::scheme_info>{};
    if (!u.has_port()) {
        texts.push_back(rebuilt(u, unchanged, ""));
        if (entry && entry->default_port) {
            texts.push_back(rebuilt(u, unchanged, std::to_string(*entry->default_port)));
            texts.push_back(rebuilt(u, unchanged, "00" + std::to_string(*entry->default_port)));
        }
    }
    if (entry && entry->empty_path_as_slash && u.path() == "/") {
        texts.push_back(rebuilt(u, [](uri_part p, std::string_view original) -> std::string {
            return p == uri_part::path ? std::string{} : std::string{original};
        }));
    }
    return texts;
}

/// Whether `a` and `b` are equivalent under `Steps` by the comparison, the order and the hash. The function objects
/// only call them, and the unit tests check that they agree.
template <uripp::normalize_steps Steps> auto equivalent(const uripp::uri_view& a, const uripp::uri_view& b) -> bool {
    return uripp::normalized_equals(a, b, Steps) &&
        uripp::normalized_compare(uripp::uri{b}, a, Steps) == std::weak_ordering::equivalent &&
        uripp::normalized_hash<Steps>{}(a) == uripp::normalized_hash<Steps>{}(b);
}

/// The changes of `text` that keep equivalence keep it: those of syntax_equivalents at the syntax-based and the
/// scheme-based level, those of scheme_equivalents at the scheme-based level. Changed texts that do not parse are
/// skipped; `checked`, when given, counts the others.
inline auto equivalence_mismatch(std::string_view text, std::size_t* checked = nullptr) -> mismatch {
    const uripp::result<uripp::uri_view> u = uripp::parse(text);
    if (!u) {
        return std::nullopt;
    }
    for (const std::string& other : syntax_equivalents(*u)) {
        if (const uripp::result<uripp::uri_view> v = uripp::parse(other)) {
            if (!equivalent<uripp::syntax_normalization>(*u, *v) || !equivalent<uripp::scheme_normalization>(*u, *v)) {
                return broken(
                    "a change that keeps syntax-based equivalence breaks it", std::string{text} + "\" and \"" + other);
            }
            if (checked != nullptr) {
                ++*checked;
            }
        }
    }
    for (const std::string& other : scheme_equivalents(*u)) {
        if (const uripp::result<uripp::uri_view> v = uripp::parse(other)) {
            if (!equivalent<uripp::scheme_normalization>(*u, *v)) {
                return broken(
                    "a change that keeps scheme-based equivalence breaks it", std::string{text} + "\" and \"" + other);
            }
            if (checked != nullptr) {
                ++*checked;
            }
        }
    }
    return std::nullopt;
}

/// A fuzz input of normalization: the steps from the low nine bits of the first two bytes, the first byte the lower,
/// and the text after them.
inline auto normalize_input_mismatch(std::string_view input) -> mismatch {
    input_reader in{input};
    const unsigned low = in.byte();
    const unsigned high = in.byte();
    const std::string_view text = in.rest();
    if (mismatch m = normalization_mismatch(text, steps_of((low | (high << 8U)) & 0x1FFU))) {
        return m;
    }
    return equivalence_mismatch(text);
}

// Percent-encoding.

/// A buffer of exactly `size` bytes on the heap, a block of its own even when empty, so that a write past its end
/// falls outside the block, where AddressSanitizer sees it.
class heap_buffer {
public:
    heap_buffer(std::size_t size, char fill) : m_size{size}, m_data{static_cast<char*>(::operator new(size))} {
        std::fill_n(m_data, size, fill);
    }

    heap_buffer(std::size_t size, std::string_view text) : heap_buffer{size, '?'} {
        std::ranges::copy(text.substr(0, size), m_data);
    }

    heap_buffer(const heap_buffer&) = delete;
    heap_buffer(heap_buffer&&) = delete;
    auto operator=(const heap_buffer&) -> heap_buffer& = delete;
    auto operator=(heap_buffer&&) -> heap_buffer& = delete;

    ~heap_buffer() { ::operator delete(m_data); }

    [[nodiscard]] auto span() noexcept -> std::span<char> { return {m_data, m_size}; }
    [[nodiscard]] auto text() const noexcept -> std::string_view { return {m_data, m_size}; }

private:
    std::size_t m_size{};
    char* m_data{};
};

/// The charsets that a fuzz input of percent-encoding chooses from.
inline auto encoding_charsets() -> std::array<uripp::charset, 8> {
    return {uripp::unreserved_chars, uripp::pchars, uripp::path_chars, uripp::query_chars, uripp::param_chars,
        uripp::fragment_chars, uripp::charset{all_bytes()}, uripp::charset{}};
}

/// `data` encoded by `set`, and decoded, with '+' for a space when `plus`: the forms into a buffer of the exact size
/// agree with the allocating ones, and leave a buffer one byte short, or any buffer on failure, unchanged; decoding in
/// place agrees too; comparing decoded forms agrees with decoding then comparing; encoding then decoding gives `data`
/// back; and text of `set` decoded then encoded by `set` is itself with each "%XX" in uppercase, decoded when `set`
/// allows its byte.
inline auto percent_encoding_mismatch(std::string_view data, const uripp::charset& set, bool plus) -> mismatch {
    const uripp::encode_options encode_options{.space_as_plus = plus};
    const std::string encoded = uripp::encode(data, set, encode_options);
    const std::size_t m = uripp::encoded_size(data, set, encode_options);
    if (m != encoded.size()) {
        return broken("encoded_size is not the length of the encoding", data);
    }
    heap_buffer exact_encoding{m, '?'};
    if (uripp::encode(exact_encoding.span(), data, set, encode_options) != m || exact_encoding.text() != encoded) {
        return broken("encoding into a buffer differs", data);
    }
    if (m > 0) {
        heap_buffer short_by_one{m - 1, '?'};
        if (error_of(uripp::encode(short_by_one.span(), data, set, encode_options)) != uripp::error::no_space ||
            short_by_one.text() != std::string(m - 1, '?')) {
            return broken("encoding into a buffer one byte short does not fail with it unchanged", data);
        }
    }
    if (!decodes_to(encoded, data, plus)) {
        return broken("decoding an encoding does not give the bytes back", data);
    }

    const uripp::decode_options decode_options{.plus_as_space = plus};
    const uripp::result<std::string> decoded = uripp::decode(data, decode_options);
    heap_buffer in_place{data.size(), data};
    const uripp::result<std::size_t> in_place_size = uripp::decode(in_place.span(), in_place.text(), decode_options);
    if (!decoded) {
        heap_buffer roomy{data.size() + 1, '?'};
        if (error_of(uripp::decoded_size(data)) != decoded.error() ||
            error_of(uripp::decode(roomy.span(), data, decode_options)) != decoded.error() ||
            roomy.text() != std::string(data.size() + 1, '?')) {
            return broken("decoding into a buffer fails otherwise, or changes it", data);
        }
        if (error_of(in_place_size) != decoded.error() || in_place.text() != data) {
            return broken("decoding in place fails otherwise, or changes the text", data);
        }
    } else {
        const std::size_t n = decoded->size();
        heap_buffer exact_decoding{n, '?'};
        if (uripp::decoded_size(data) != n || uripp::decode(exact_decoding.span(), data, decode_options) != n ||
            exact_decoding.text() != *decoded) {
            return broken("decoding into a buffer differs", data);
        }
        if (n > 0) {
            heap_buffer short_by_one{n - 1, '?'};
            if (error_of(uripp::decode(short_by_one.span(), data, decode_options)) != uripp::error::no_space ||
                short_by_one.text() != std::string(n - 1, '?')) {
                return broken("decoding into a buffer one byte short does not fail with it unchanged", data);
            }
        }
        if (in_place_size != n || in_place.text().substr(0, n) != *decoded ||
            in_place.text().substr(n) != data.substr(n)) {
            return broken("decoding in place differs", data);
        }
    }

    std::vector<std::string> candidates{std::string{data}};
    if (decoded) {
        std::string flipped = *decoded;
        std::ranges::transform(flipped, flipped.begin(), flip_case);
        candidates.insert(candidates.end(), {*decoded, flipped, *decoded + "a"});
        if (!decoded->empty()) {
            candidates.push_back(decoded->substr(0, decoded->size() - 1));
        }
    }
    for (const std::string& bytes : candidates) {
        const bool equal = decoded.has_value() && *decoded == bytes;
        const bool iequal = decoded.has_value() && ascii_lowercase(*decoded) == ascii_lowercase(bytes);
        if (uripp::decoded_equals(data, bytes, decode_options) != equal ||
            uripp::decoded_iequals(data, bytes, decode_options) != iequal) {
            return broken("comparing decoded forms differs from decoding then comparing",
                std::string{data} + "\" and \"" + bytes);
        }
    }

    if (!plus && uripp::validate(data, set)) {
        std::string canonical;
        for (std::size_t i = 0; i < data.size(); ++i) {
            if (rfc_percent_at(data, i)) {
                const auto c = static_cast<char>(std::stoi(std::string{data.substr(i + 1, 2)}, nullptr, 16));
                canonical += c != '%' && set.contains(c) ? std::string{c} : percent_encoded(c, true);
                i += 2;
            } else {
                canonical += data[i];
            }
        }
        if (!decoded || uripp::encode(*decoded, set) != canonical) {
            return broken("text of a charset decoded then encoded is not its canonical form", data);
        }
    }
    return std::nullopt;
}

/// A fuzz input of percent-encoding: the low three bits of the first byte choose the charset of encoding_charsets,
/// the next bit '+' for a space, and the rest is the data.
inline auto percent_input_mismatch(std::string_view input) -> mismatch {
    input_reader in{input};
    const std::uint8_t choice = in.byte();
    return percent_encoding_mismatch(in.rest(), encoding_charsets()[choice & 7U], (choice & 8U) != 0);
}

} // namespace uripp_test
