// Sorts every case of the URL test data of web-platform-tests by the cause of the difference between uripp, which
// follows RFC 3986, and the WHATWG URL Standard. Matching WHATWG is no goal: the test prints how many cases each cause
// explains, with examples, and fails on a difference that no known cause explains, which may be a bug of uripp.

#include "uripp.hpp"
#include "uripp/detail/ascii.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <iostream>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

struct wpt_case {
    std::string input{};
    std::optional<std::string> base{};
    /// Empty when WHATWG rejects the case.
    std::optional<std::string> href{};
};

/// Reads the cases of urltestdata.json, an unchanged copy of url/resources/urltestdata.json of web-platform-tests. Its
/// first entry, "See ../README.md", points to url/README.md there, which describes the format:
/// https://github.com/web-platform-tests/wpt/blob/db49fbe837e09ba20962e232f6cd5c5085e5cde3/url/README.md
/// JSON has no comments, so the array holds comments as strings among the cases, which are objects.
auto load_cases() -> std::vector<wpt_case> {
    std::ifstream in{URIPP_URLTESTDATA};
    const nlohmann::json data = nlohmann::json::parse(in);
    std::vector<wpt_case> cases;
    for (const nlohmann::json& item : data) {
        if (!item.is_object()) {
            continue;
        }
        wpt_case c{.input = item.at("input").get<std::string>()};
        if (!item.at("base").is_null()) {
            c.base = item.at("base").get<std::string>();
        }
        if (!item.contains("failure")) {
            c.href = item.at("href").get<std::string>();
        }
        cases.push_back(std::move(c));
    }
    return cases;
}

/// The result of uripp: the input parsed as a URI, or as a reference resolved against the base.
auto run_uripp(const wpt_case& c) -> uripp::result<uripp::uri> {
    if (!c.base) {
        return uripp::parse(c.input, uripp::grammar::uri).transform([](uripp::uri_view v) -> uripp::uri {
            return uripp::uri{v};
        });
    }
    const auto base = uripp::parse(*c.base, uripp::grammar::uri);
    if (!base) {
        return std::unexpected{base.error()};
    }
    const auto ref = uripp::parse(c.input);
    if (!ref) {
        return std::unexpected{ref.error()};
    }
    return uripp::resolve(*base, *ref);
}

/// The normalization that the WHATWG parser does on every URL.
constexpr uripp::normalize_steps whatwg_steps{
    .lowercase_scheme = true,
    .lowercase_host = true,
    .canonical_ipv6 = true,
    .remove_dot_segments = true,
    .empty_path_as_slash = true,
    .remove_empty_port = true,
    .remove_default_port = true,
};

enum class cause : std::uint8_t {
    identical,
    whatwg_normalizes,
    both_reject,
    whitespace_and_controls,
    backslash,
    non_ascii,
    invalid_percent,
    extra_at,
    colon_in_first_segment,
    other_forbidden_ascii,
    file_rules,
    opaque_base,
    port_out_of_range,
    empty_host,
    host_forbidden,
    invalid_ipv4,
    special_slashes,
    host_decoding,
    ipv4_forms,
    encoded_dot_segments,
    empty_userinfo,
    port_leading_zeros,
    query_encoding,
    unexplained,
};

constexpr std::array<std::string_view, static_cast<std::size_t>(cause::unexplained) + 1> descriptions{
    "same text",
    "same after the normalization WHATWG always does: lowercase scheme and host, no default or empty port, no dot "
    "segments, \"/\" for an empty path, the RFC 5952 text of an IPv6 address",
    "both reject",
    "uripp rejects spaces and control bytes; WHATWG strips them at both ends, removes tabs and newlines, and "
    "percent-encodes the rest",
    "uripp rejects '\\'; WHATWG reads it as '/' in a special URL",
    "uripp rejects non-ASCII bytes; WHATWG percent-encodes them, or maps a host by IDNA",
    "uripp rejects a '%' without two hexadecimal digits after it; WHATWG keeps it",
    "uripp rejects a second '@' in an authority; WHATWG ends the userinfo at the last '@'",
    "uripp rejects a ':' in the first segment of a relative path; WHATWG reads the reference as a path",
    "uripp rejects other ASCII bytes where RFC 3986 does not allow them, such as '\"', '<', '`', '{', '|', a '[' "
    "outside a host or a second '#'; WHATWG accepts them, percent-encoding some",
    "file URLs: WHATWG reads an authority whatever the number of slashes, decodes the host and empties a localhost "
    "host, rejects a port, keeps Windows drive letters in the path, and takes the path of a file base for \"file:\"",
    "WHATWG rejects a relative reference against a base whose path is not hierarchical; uripp resolves it",
    "WHATWG rejects a port above 65535; uripp fails only when the number is read",
    "WHATWG rejects a special URL without a host, and an empty host with userinfo or a port",
    "WHATWG percent-decodes a special host and rejects a forbidden code point or a failure of IDNA; uripp keeps the "
    "host as written",
    "WHATWG rejects a special host that ends in a number but is no IPv4 address; for RFC 3986 it is a registered name",
    "WHATWG reads an authority after a special scheme whatever the number of slashes, and \"http:x\" against an "
    "http base as relative; for RFC 3986 these are paths, or authorities with an empty host",
    "WHATWG percent-decodes a special host and maps it by IDNA or reads it as IPv4; uripp keeps the host as written",
    "WHATWG reads hexadecimal, octal and short forms of a special host as IPv4 and writes dotted decimal; for RFC 3986 "
    "they are registered names",
    "WHATWG removes \"%2e\" segments as dot segments; RFC 3986 does not take them for dots",
    "WHATWG drops an empty password, and an empty userinfo",
    "WHATWG writes a port with leading zeros as its number",
    "WHATWG percent-encodes ' in the query of a special URL",
    "no known cause",
};

auto lowercase(std::string_view text) -> std::string {
    std::string out{text};
    std::ranges::transform(out, out.begin(), [](char c) -> char { return uripp::detail::ascii_to_lower(c); });
    return out;
}

auto is_special(std::string_view scheme) -> bool {
    constexpr std::array<std::string_view, 6> special{"ftp", "file", "http", "https", "ws", "wss"};
    return std::ranges::contains(special, lowercase(scheme));
}

/// The scheme that starts `text`, by RFC 3986.
auto scheme_of(std::string_view text) -> std::string_view {
    const std::size_t colon = text.find(':');
    if (colon == std::string_view::npos || colon == 0 || !uripp::alpha_chars.contains(text[0])) {
        return {};
    }
    const std::string_view scheme = text.substr(0, colon);
    return std::ranges::all_of(scheme, [](char c) -> bool { return uripp::scheme_chars.contains(c); })
        ? scheme
        : std::string_view{};
}

auto has_byte(std::string_view text, auto predicate) -> bool {
    return std::ranges::any_of(text, [&](char c) -> bool { return predicate(static_cast<unsigned char>(c)); });
}

/// The "ends in a number" check of the WHATWG host parser: a last label of digits, or of "0x" and hexadecimal digits.
auto ends_in_number(std::string_view host) -> bool {
    if (host.size() > 1 && host.back() == '.') {
        host.remove_suffix(1);
    }
    const std::size_t dot = host.rfind('.');
    std::string_view last = dot == std::string_view::npos ? host : host.substr(dot + 1);
    const auto all = [](std::string_view s, const uripp::charset& set) -> bool {
        return std::ranges::all_of(s, [&](char c) -> bool { return set.contains(c); });
    };
    if (!last.empty() && all(last, uripp::digit_chars)) {
        return true;
    }
    if (last.size() >= 2 && last[0] == '0' && (last[1] == 'x' || last[1] == 'X')) {
        last.remove_prefix(2);
        return all(last, uripp::hexdig_chars);
    }
    return false;
}

/// An input that starts with a special scheme followed by other than two slashes, or a reference of three slashes
/// against a special base.
auto has_special_slashes(const wpt_case& c) -> bool {
    const std::string_view scheme = scheme_of(c.input);
    if (!scheme.empty()) {
        const std::string_view rest = std::string_view{c.input}.substr(scheme.size() + 1);
        const std::size_t slashes = std::min(rest.find_first_not_of('/'), rest.size());
        return is_special(scheme) && slashes != 2;
    }
    return c.base && is_special(scheme_of(*c.base)) && c.input.starts_with("///");
}

auto has_encoded_dot_segment(std::string_view path) -> bool {
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t slash = std::min(path.find('/', begin), path.size());
        const std::string segment = lowercase(path.substr(begin, slash - begin));
        if (segment == "%2e" || segment == ".%2e" || segment == "%2e." || segment == "%2e%2e") {
            return true;
        }
        begin = slash + 1;
    }
    return false;
}

auto uripp_rejects(const wpt_case& c, uripp::error e) -> cause {
    const std::string text = c.input + c.base.value_or("");
    if (has_byte(text, [](unsigned char b) -> bool { return b <= 0x20 || b == 0x7F; })) {
        return cause::whitespace_and_controls;
    }
    if (text.contains('\\')) {
        return cause::backslash;
    }
    if (has_byte(text, [](unsigned char b) -> bool { return b >= 0x80; })) {
        return cause::non_ascii;
    }
    if (e == uripp::error::invalid_percent_encoding) {
        return cause::invalid_percent;
    }
    if (std::ranges::count(c.input, '@') >= 2) {
        return cause::extra_at;
    }
    if (e == uripp::error::colon_in_first_segment) {
        return cause::colon_in_first_segment;
    }
    if (e == uripp::error::invalid_character) {
        return cause::other_forbidden_ascii;
    }
    return cause::unexplained;
}

auto has_opaque_base(const wpt_case& c) -> bool {
    if (!c.base || !scheme_of(c.input).empty()) {
        return false;
    }
    const auto base = uripp::parse(*c.base, uripp::grammar::uri);
    return base && !base->has_authority() && !base->path().starts_with('/');
}

auto whatwg_rejects(const wpt_case& c, const uripp::uri& u) -> cause {
    const bool special = is_special(u.scheme());
    if (lowercase(u.scheme()) == "file") {
        return cause::file_rules;
    }
    if (has_opaque_base(c)) {
        return cause::opaque_base;
    }
    if (!u.port_number()) {
        return cause::port_out_of_range;
    }
    const bool empty_host = !u.has_authority() || u.host().empty();
    if (empty_host && (special || u.has_userinfo() || u.has_port())) {
        return cause::empty_host;
    }
    if (special && u.host().contains('%')) {
        return cause::host_forbidden;
    }
    if (special && ends_in_number(u.host())) {
        return cause::invalid_ipv4;
    }
    return cause::unexplained;
}

auto both_accept(const wpt_case& c, const uripp::uri& u) -> cause {
    const bool special = is_special(u.scheme());
    if (lowercase(u.scheme()) == "file") {
        return cause::file_rules;
    }
    if (has_special_slashes(c)) {
        return cause::special_slashes;
    }
    if (special && u.host().contains('%')) {
        return cause::host_decoding;
    }
    if (special && ends_in_number(u.host())) {
        return cause::ipv4_forms;
    }
    if (has_encoded_dot_segment(u.path())) {
        return cause::encoded_dot_segments;
    }
    if (u.has_userinfo() && (u.has_password() ? u.password().empty() : u.user().empty())) {
        return cause::empty_userinfo;
    }
    if (u.port().size() > 1 && u.port().starts_with('0')) {
        return cause::port_leading_zeros;
    }
    if (special && u.query().contains('\'')) {
        return cause::query_encoding;
    }
    return cause::unexplained;
}

auto cause_of(const wpt_case& c, const uripp::result<uripp::uri>& r) -> cause {
    if (!c.href) {
        return r ? whatwg_rejects(c, *r) : cause::both_reject;
    }
    if (!r) {
        return uripp_rejects(c, r.error());
    }
    if (r->text() == *c.href) {
        return cause::identical;
    }
    const auto normalized = uripp::normalize(*r, whatwg_steps);
    if (normalized && normalized->text() == *c.href) {
        return cause::whatwg_normalizes;
    }
    return both_accept(c, *r);
}

/// Bytes outside printable ASCII written as "\xHH", so that the report prints the same on every console.
auto printable(std::string_view text) -> std::string {
    std::string out;
    for (const char c : text) {
        const auto b = static_cast<unsigned char>(c);
        out += b < 0x20 || b >= 0x7F ? std::format("\\x{:02X}", b) : std::string(1, c);
    }
    return out;
}

auto describe(const wpt_case& c, const uripp::result<uripp::uri>& r) -> std::string {
    return std::format("input \"{}\", base {}, WHATWG {}, uripp {}", printable(c.input),
        c.base ? std::format("\"{}\"", printable(*c.base)) : "none",
        c.href ? std::format("\"{}\"", printable(*c.href)) : "rejects",
        r ? std::format("\"{}\"", printable(r->text()))
          : std::format("rejects: {}", make_error_code(r.error()).message()));
}

TEST(whatwg_difference, every_difference_has_a_known_cause) {
    constexpr std::size_t examples_shown = 2;
    std::array<std::vector<std::string>, descriptions.size()> by_cause;
    const std::vector<wpt_case> cases = load_cases();
    for (const wpt_case& c : cases) {
        const uripp::result<uripp::uri> r = run_uripp(c);
        const cause found = cause_of(c, r);
        by_cause.at(static_cast<std::size_t>(found)).push_back(describe(c, r));
        if (found == cause::unexplained) {
            ADD_FAILURE() << "a difference with no known cause: " << describe(c, r);
        }
    }
    std::cout << std::format("{} cases of urltestdata.json\n", cases.size());
    for (std::size_t i = 0; i < by_cause.size(); ++i) {
        if (by_cause.at(i).empty()) {
            continue;
        }
        std::cout << std::format("\n{:4}  {}\n", by_cause.at(i).size(), descriptions.at(i));
        for (const std::string& example : by_cause.at(i) | std::views::take(examples_shown)) {
            std::cout << std::format("      {}\n", example);
        }
    }
    EXPECT_FALSE(cases.empty());
}

} // namespace
