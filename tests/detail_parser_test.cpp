#include "test_support.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace {

using uripp::error;
using uripp::grammar;
using uripp::host_kind;
using uripp::detail::component;
using uripp::detail::offset_table;
using uripp::detail::parse_offsets;
using uripp::detail::validate_component;
using uripp_test::all_components;
using uripp_test::ends_of;
using uripp_test::error_of;
using namespace std::string_view_literals;

/// The component when it exists, or nothing.
auto component_of(const offset_table& table, component c, std::string_view text) -> std::optional<std::string_view> {
    if (!table.has(c, text.size())) {
        return std::nullopt;
    }
    return table.slice(c, text);
}

/// The components of a parse; a missing one is nothing.
struct parts {
    std::optional<std::string_view> scheme{};
    std::optional<std::string_view> userinfo{};
    std::optional<std::string_view> host{};
    host_kind kind{host_kind::none};
    std::optional<std::string_view> port{};
    std::string_view path{};
    std::optional<std::string_view> query{};
    std::optional<std::string_view> fragment{};
};

/// Parses `text` and checks its components against `expected`.
auto expect_parts(std::string_view text, const parts& expected, grammar g = grammar::uri_reference) -> void {
    SCOPED_TRACE(text);
    const uripp::result<offset_table> table = parse_offsets(text, g);
    ASSERT_TRUE(table.has_value()) << ::testing::PrintToString(table);
    EXPECT_EQ(component_of(*table, component::scheme, text), expected.scheme);
    EXPECT_EQ(component_of(*table, component::userinfo, text), expected.userinfo);
    EXPECT_EQ(component_of(*table, component::host, text), expected.host);
    EXPECT_EQ(table->host_kind(), expected.kind);
    EXPECT_EQ(component_of(*table, component::port, text), expected.port);
    EXPECT_EQ(component_of(*table, component::path, text), expected.path);
    EXPECT_EQ(component_of(*table, component::query, text), expected.query);
    EXPECT_EQ(component_of(*table, component::fragment, text), expected.fragment);
}

auto parse_error(std::string_view text, grammar g = grammar::uri_reference) -> std::optional<error> {
    return error_of(parse_offsets(text, g));
}

// Decomposition (requirements appendix B.5)

TEST(detail_parser, decomposition_examples) {
    expect_parts("https://user:pw@example.com:8443/a/b?x=1#top",
        {.scheme = "https",
            .userinfo = "user:pw",
            .host = "example.com",
            .kind = host_kind::name,
            .port = "8443",
            .path = "/a/b",
            .query = "x=1",
            .fragment = "top"});
    expect_parts("ldap://[2001:db8::7]/c=GB?objectClass?one",
        {.scheme = "ldap",
            .host = "[2001:db8::7]",
            .kind = host_kind::ipv6,
            .path = "/c=GB",
            .query = "objectClass?one"});
    expect_parts("qemu+ssh://root@10.0.0.1:22/system?socket=/run/x",
        {.scheme = "qemu+ssh",
            .userinfo = "root",
            .host = "10.0.0.1",
            .kind = host_kind::ipv4,
            .port = "22",
            .path = "/system",
            .query = "socket=/run/x"});
    expect_parts("qemu:///system", {.scheme = "qemu", .host = "", .kind = host_kind::name, .path = "/system"});
    expect_parts("file:///etc/hosts", {.scheme = "file", .host = "", .kind = host_kind::name, .path = "/etc/hosts"});
    expect_parts("mailto:a@example.org", {.scheme = "mailto", .path = "a@example.org"});
    expect_parts("urn:isbn:0451450523", {.scheme = "urn", .path = "isbn:0451450523"});
    expect_parts("http://0x7f.1:/?#",
        {.scheme = "http",
            .host = "0x7f.1",
            .kind = host_kind::name,
            .port = "",
            .path = "/",
            .query = "",
            .fragment = ""});
    expect_parts("//h/p", {.host = "h", .kind = host_kind::name, .path = "/p"});
    expect_parts("../x?y#z", {.path = "../x", .query = "y", .fragment = "z"});
    expect_parts("", {});
}

TEST(detail_parser, existence_of_empty_components) {
    const auto has = [](std::string_view text, component c) -> bool {
        const auto table = parse_offsets(text);
        EXPECT_TRUE(table.has_value()) << text;
        return table && table->has(c, text.size());
    };
    EXPECT_TRUE(has("http://a/?", component::query));
    EXPECT_FALSE(has("http://a/", component::query));
    EXPECT_TRUE(has("file:///etc/hosts", component::authority));
    EXPECT_TRUE(has("//@h", component::userinfo));
    EXPECT_TRUE(has("//@h", component::user));
    EXPECT_FALSE(has("//@h", component::password));
    EXPECT_TRUE(has("//u:@h", component::password));
    EXPECT_TRUE(has("qemu:///system", component::host));
    EXPECT_TRUE(has("//h:/", component::port));
    EXPECT_FALSE(has("//h/", component::port));
    EXPECT_TRUE(has("#", component::fragment));
    EXPECT_FALSE(has("a", component::authority));
    EXPECT_FALSE(has("a", component::host));
    expect_parts("//@h", {.userinfo = "", .host = "h", .kind = host_kind::name});
    expect_parts("//u:@h", {.userinfo = "u:", .host = "h", .kind = host_kind::name});
    expect_parts("//u:p:q@h", {.userinfo = "u:p:q", .host = "h", .kind = host_kind::name});
    const auto table = parse_offsets("//u:p:q@h");
    ASSERT_TRUE(table.has_value());
    EXPECT_EQ(table->slice(component::user, "//u:p:q@h"), "u");
    EXPECT_EQ(table->slice(component::password, "//u:p:q@h"), "p:q");
}

// Grammars (PARSE-1, PARSE-2, PARSE-9)

TEST(detail_parser, uri_reference_takes_a_scheme_and_colon_as_a_uri) {
    expect_parts("a:b", {.scheme = "a", .path = "b"});
    expect_parts("C:/x", {.scheme = "C", .path = "/x"});
    expect_parts("a+b-c.d:", {.scheme = "a+b-c.d", .path = ""});
    expect_parts("a1:/", {.scheme = "a1", .path = "/"});
}

TEST(detail_parser, uri_requires_a_scheme_and_allows_a_fragment) {
    expect_parts("a:b#f", {.scheme = "a", .path = "b", .fragment = "f"}, grammar::uri);
    EXPECT_EQ(parse_error("", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("ab", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("1ab:c", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("ab cd:e", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("//h/p", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("ab/c:d", grammar::uri), error::missing_scheme);
}

TEST(detail_parser, absolute_uri_requires_a_scheme_and_rejects_a_fragment) {
    expect_parts("a:b?q", {.scheme = "a", .path = "b", .query = "q"}, grammar::absolute_uri);
    EXPECT_EQ(parse_error("http://a/b#c", grammar::absolute_uri), error::fragment_not_allowed);
    EXPECT_EQ(parse_error("a:#", grammar::absolute_uri), error::fragment_not_allowed);
    EXPECT_EQ(parse_error("", grammar::absolute_uri), error::missing_scheme);
    EXPECT_EQ(parse_error("/a", grammar::absolute_uri), error::missing_scheme);
    // Bytes before the '#' are checked first.
    EXPECT_EQ(parse_error("a:b c#", grammar::absolute_uri), error::invalid_character);
}

TEST(detail_parser, relative_ref_rejects_a_scheme) {
    EXPECT_EQ(parse_error("a:b", grammar::relative_ref), error::scheme_not_allowed);
    EXPECT_EQ(parse_error("http://h/", grammar::relative_ref), error::scheme_not_allowed);
    expect_parts("", {}, grammar::relative_ref);
    expect_parts("//h", {.host = "h", .kind = host_kind::name}, grammar::relative_ref);
    expect_parts("/a:b", {.path = "/a:b"}, grammar::relative_ref);
    expect_parts("a/b:c", {.path = "a/b:c"}, grammar::relative_ref);
    expect_parts("?q#f", {.path = "", .query = "q", .fragment = "f"}, grammar::relative_ref);
    EXPECT_EQ(parse_error("1a:b", grammar::relative_ref), error::colon_in_first_segment);
}

TEST(detail_parser, empty_text_is_an_empty_relative_reference) {
    for (const grammar g : {grammar::uri_reference, grammar::relative_ref}) {
        const auto table = parse_offsets("", g);
        ASSERT_TRUE(table.has_value());
        EXPECT_EQ(*table, offset_table{});
    }
}

// Errors (design 5.5)

TEST(detail_parser, error_table_of_the_design) {
    EXPECT_EQ(parse_error("1a:b"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("./1a:b"), std::nullopt);
    expect_parts("a//b", {.path = "a//b"});
    EXPECT_EQ(parse_error("a%2"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("http://a b/"), error::invalid_character);
    EXPECT_EQ(parse_error("http://a@b@c/"), error::invalid_character);
    EXPECT_EQ(parse_error("http://u:p%zz@h/"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//h:x y@z"), error::invalid_character);
    EXPECT_EQ(parse_error("http://h:8%30/"), error::invalid_port);
    expect_parts(
        "http://h:65536/", {.scheme = "http", .host = "h", .kind = host_kind::name, .port = "65536", .path = "/"});
    EXPECT_EQ(parse_error("http://[::1"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("http://[::1/x]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("http://[::1]x/"), error::invalid_character);
    EXPECT_EQ(parse_error("http://[fe80::1%25eth0]/"), error::invalid_ip_literal);
    expect_parts("http://[v1.x]/", {.scheme = "http", .host = "[v1.x]", .kind = host_kind::ipvfuture, .path = "/"});
    expect_parts("http:///x", {.scheme = "http", .host = "", .kind = host_kind::name, .path = "/x"});
    EXPECT_EQ(parse_error("http://a/[x]"), error::invalid_character);
    EXPECT_EQ(parse_error("foo://h#a#b"), error::invalid_character);
}

TEST(detail_parser, the_first_offending_byte_from_the_left_decides_the_error) {
    EXPECT_EQ(parse_error("a%zz b"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("a b%zz"), error::invalid_character);
    EXPECT_EQ(parse_error("1a:b c"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("1 a:b"), error::invalid_character);
    EXPECT_EQ(parse_error("//u%zz@h:x"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//u@h:x/%zz"), error::invalid_port);
    EXPECT_EQ(parse_error("//h:x y@z"), error::invalid_character); // "h:x y" is the userinfo
    EXPECT_EQ(parse_error("//[::1%]:x"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[::1]x:y"), error::invalid_character);
    EXPECT_EQ(parse_error("a:b#c d", grammar::absolute_uri), error::fragment_not_allowed);
    EXPECT_EQ(parse_error("a:b c#d", grammar::absolute_uri), error::invalid_character);
    EXPECT_EQ(parse_error("a:%zz#", grammar::absolute_uri), error::invalid_percent_encoding);
}

TEST(detail_parser, a_missing_scheme_comes_before_any_other_error) {
    EXPECT_EQ(parse_error("ab cd:e", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error(" a:b", grammar::uri), error::missing_scheme);
    EXPECT_EQ(parse_error("%zz", grammar::absolute_uri), error::missing_scheme);
    EXPECT_EQ(parse_error("//h:x", grammar::absolute_uri), error::missing_scheme);
    EXPECT_EQ(parse_error("1a:b", grammar::uri), error::missing_scheme);
    // With a scheme, the bytes after it are checked as usual.
    EXPECT_EQ(parse_error("a:b c", grammar::uri), error::invalid_character);
}

TEST(detail_parser, forbidden_bytes_are_invalid_in_every_component) {
    // PARSE-3: controls, space, DEL, bytes from 0x80, and "<>\^`{|}.
    std::string forbidden;
    for (int b = 0; b <= 0x20; ++b) {
        forbidden.push_back(static_cast<char>(b));
    }
    for (int b = 0x7F; b <= 0xFF; ++b) {
        forbidden.push_back(static_cast<char>(b));
    }
    forbidden += "\"<>\\^`{|}";
    for (const char b : forbidden) {
        SCOPED_TRACE(static_cast<int>(static_cast<unsigned char>(b)));
        const auto at = [b](std::string_view prefix, std::string_view suffix) -> std::optional<error> {
            std::string text{prefix};
            text.push_back(b);
            text += suffix;
            return parse_error(text);
        };
        EXPECT_EQ(at("a", ":b"), error::invalid_character); // ends the scheme, then the segment
        EXPECT_EQ(at("http:", ""), error::invalid_character);
        EXPECT_EQ(at("http://u", "@h/"), error::invalid_character);
        EXPECT_EQ(at("http://", "/"), error::invalid_character);
        EXPECT_EQ(at("http://h", "/"), error::invalid_character);
        EXPECT_EQ(at("http://h:1", "/"), error::invalid_port);
        EXPECT_EQ(at("http://h/", ""), error::invalid_character);
        EXPECT_EQ(at("http://h/?", ""), error::invalid_character);
        EXPECT_EQ(at("http://h/#", ""), error::invalid_character);
        EXPECT_EQ(at("", "a"), error::invalid_character);
        EXPECT_EQ(at("/", "a"), error::invalid_character);
        EXPECT_EQ(at("a/", "a"), error::invalid_character);
        EXPECT_EQ(at("//[v1.", "]"), error::invalid_ip_literal);
    }
}

TEST(detail_parser, brackets_are_invalid_outside_an_ip_literal) {
    EXPECT_EQ(parse_error("http://h/["), error::invalid_character);
    EXPECT_EQ(parse_error("http://h/?]"), error::invalid_character);
    EXPECT_EQ(parse_error("http://h/#["), error::invalid_character);
    EXPECT_EQ(parse_error("//a[b]"), error::invalid_character);
    EXPECT_EQ(parse_error("//a]b"), error::invalid_character);
    EXPECT_EQ(parse_error("//[::1]@h"), error::invalid_character); // '[' in the userinfo
    EXPECT_EQ(parse_error("a[b"), error::invalid_character);
}

TEST(detail_parser, percent_must_be_followed_by_two_hexadecimal_digits) {
    EXPECT_EQ(parse_error("//u%zz@h"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//u%4@h"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//h%2/"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//h:%41"), error::invalid_port);
    EXPECT_EQ(parse_error("/a%"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("?%g0"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("#%0"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("a%2"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("a:%"), error::invalid_percent_encoding);
    EXPECT_EQ(parse_error("//[::1%"), error::invalid_ip_literal);
    expect_parts("/%aF%Bc%00", {.path = "/%aF%Bc%00"});
    expect_parts("%3A", {.path = "%3A"}); // an encoded ':' is no colon in the first segment
    expect_parts("//%31.2.3.4", {.host = "%31.2.3.4", .kind = host_kind::name}); // nothing is decoded
}

TEST(detail_parser, first_at_separates_userinfo_and_host) {
    EXPECT_EQ(parse_error("//a@b@c/"), error::invalid_character);
    EXPECT_EQ(parse_error("//@@"), error::invalid_character);
    expect_parts("//a:b@c:1", {.userinfo = "a:b", .host = "c", .kind = host_kind::name, .port = "1"});
    // A '/', '?' or '#' ends the authority, so a later '@' is in the path, query or fragment.
    expect_parts("//h/a@b", {.host = "h", .kind = host_kind::name, .path = "/a@b"});
    expect_parts("//h?a@b", {.host = "h", .kind = host_kind::name, .query = "a@b"});
    expect_parts("//h#a@b", {.host = "h", .kind = host_kind::name, .fragment = "a@b"});
}

TEST(detail_parser, host_kinds) {
    const auto kind = [](std::string_view text) -> host_kind {
        const auto table = parse_offsets(text);
        EXPECT_TRUE(table.has_value()) << text;
        return table ? table->host_kind() : host_kind::none;
    };
    EXPECT_EQ(kind("a:b"), host_kind::none);
    EXPECT_EQ(kind("/a"), host_kind::none);
    EXPECT_EQ(kind("//"), host_kind::name);
    EXPECT_EQ(kind("//example.com"), host_kind::name);
    EXPECT_EQ(kind("//1.2.3.4"), host_kind::ipv4);
    EXPECT_EQ(kind("//u@1.2.3.4:80/"), host_kind::ipv4);
    EXPECT_EQ(kind("//255.255.255.255"), host_kind::ipv4);
    for (const std::string_view name :
        {"0x7f.1", "0177.0.0.1", "2130706433", "1.2.3.04", "1.2.3.4.5", "256.1.1.1", "1.2.3.", "1.2.3.4a"}) {
        EXPECT_EQ(kind("//" + std::string{name}), host_kind::name) << name;
    }
    EXPECT_EQ(kind("//[::1]"), host_kind::ipv6);
    EXPECT_EQ(kind("//[::ffff:192.0.2.1]:8080"), host_kind::ipv6);
    EXPECT_EQ(kind("//[v7.x:y]"), host_kind::ipvfuture);
    EXPECT_EQ(kind("//[V7.x]"), host_kind::ipvfuture);
}

TEST(detail_parser, ip_literal_errors) {
    EXPECT_EQ(parse_error("//[]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[v]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[vz.x]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[v1.]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[1::2::3]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[::1"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[::1?]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[::1]]"), error::invalid_character);
    EXPECT_EQ(parse_error("//u@[::1]x"), error::invalid_character);
    EXPECT_EQ(parse_error("//[1.2.3.4]"), error::invalid_ip_literal);
    EXPECT_EQ(parse_error("//[::1@x]"), error::invalid_character);
    EXPECT_EQ(parse_error("//x@[::1@]"), error::invalid_ip_literal);
}

TEST(detail_parser, port_is_digits_of_any_count) {
    expect_parts("//h:", {.host = "h", .kind = host_kind::name, .port = ""});
    expect_parts("//h:0080", {.host = "h", .kind = host_kind::name, .port = "0080"});
    expect_parts("//[::1]:", {.host = "[::1]", .kind = host_kind::ipv6, .port = ""});
    // A port of a thousand digits parses; only its number is out of range (SEC-2).
    const std::string long_port = "//h:" + std::string(1000, '9') + "/";
    expect_parts(long_port,
        {.host = "h", .kind = host_kind::name, .port = std::string_view{long_port}.substr(4, 1000), .path = "/"});
    EXPECT_EQ(parse_error("//h:8a"), error::invalid_port);
    EXPECT_EQ(parse_error("//h:1:2"), error::invalid_port);
    EXPECT_EQ(parse_error("//h::"), error::invalid_port);
    EXPECT_EQ(parse_error("//[::1]:x"), error::invalid_port);
    EXPECT_EQ(parse_error("//h:1]"), error::invalid_port);
}

TEST(detail_parser, first_segment_of_a_relative_path_has_no_colon) {
    EXPECT_EQ(parse_error(":a"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("-a:b"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("@:x"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("a%41:b"), error::colon_in_first_segment);
    EXPECT_EQ(parse_error("a b:c"), error::invalid_character);
    expect_parts("a/b:c", {.path = "a/b:c"});
    expect_parts("/a:b", {.path = "/a:b"});
    expect_parts("ab?c:d", {.path = "ab", .query = "c:d"});
    expect_parts("ab#c:d", {.path = "ab", .fragment = "c:d"});
}

TEST(detail_parser, a_path_without_authority_never_starts_with_two_slashes) {
    expect_parts("a:/b//c", {.scheme = "a", .path = "/b//c"});
    expect_parts("a:b//c", {.scheme = "a", .path = "b//c"});
    expect_parts("/.//a", {.path = "/.//a"});
    expect_parts("a:/.//a", {.scheme = "a", .path = "/.//a"});
    expect_parts("//h//a", {.host = "h", .kind = host_kind::name, .path = "//a"});
}

TEST(detail_parser, query_and_fragment_allow_slash_and_question_mark) {
    expect_parts("?a/b?c", {.query = "a/b?c"});
    expect_parts("#a/b?c", {.fragment = "a/b?c"});
    expect_parts("a:?#", {.scheme = "a", .query = "", .fragment = ""});
    EXPECT_EQ(parse_error("?a#b#c"), error::invalid_character);
}

// Length (PARSE-10, SEC-2)

TEST(detail_parser, input_longer_than_the_limit_is_input_too_long_whatever_its_content) {
    const std::string bad(5, '\0');
    EXPECT_EQ(error_of(parse_offsets(bad, grammar::uri_reference, 4)), error::input_too_long);
    EXPECT_EQ(error_of(parse_offsets(bad, grammar::uri_reference, 5)), error::invalid_character);
    EXPECT_EQ(error_of(parse_offsets("a", grammar::uri_reference, 0)), error::input_too_long);
    EXPECT_TRUE(parse_offsets("", grammar::uri_reference, 0).has_value());
}

TEST(detail_parser, limit_above_max_length_counts_as_max_length) {
    using uripp::detail::input_limit;
    EXPECT_EQ(input_limit(std::numeric_limits<std::size_t>::max()), uripp::max_length);
    EXPECT_EQ(input_limit(uripp::max_length + 1), uripp::max_length);
    EXPECT_EQ(input_limit(uripp::max_length), uripp::max_length);
    EXPECT_EQ(input_limit(3), 3U);
    EXPECT_TRUE(parse_offsets("a", grammar::uri_reference, std::numeric_limits<std::size_t>::max()));
}

TEST(detail_parser, default_limit_is_max_length) {
    // The library parses the text it assembles itself with this limit; any text up to max_length passes it.
    const std::string long_text(8'000'001, 'a');
    EXPECT_TRUE(parse_offsets(long_text).has_value());
    EXPECT_EQ(parse_offsets(long_text, grammar::uri_reference),
        parse_offsets(long_text, grammar::uri_reference, uripp::max_length));
}

// Consistency of the grammars, and round trips, over many generated inputs

/// Checks what every successful parse must satisfy.
auto check_table(std::string_view text, const offset_table& table) -> void {
    const std::size_t n = text.size();
    const auto ends = ends_of(table, n);
    for (std::size_t k = 1; k < ends.size(); ++k) {
        EXPECT_LE(ends[k - 1], ends[k]);
    }
    EXPECT_LE(ends[6], n);
    EXPECT_EQ(table.host_kind() == host_kind::none, !table.has(component::authority, n));

    // The text is its components and their delimiters, in order.
    std::string rebuilt;
    if (table.has(component::scheme, n)) {
        rebuilt.append(table.slice(component::scheme, text)).append(":");
    }
    if (table.has(component::authority, n)) {
        rebuilt.append("//");
        if (table.has(component::userinfo, n)) {
            rebuilt.append(table.slice(component::user, text));
            if (table.has(component::password, n)) {
                rebuilt.append(":").append(table.slice(component::password, text));
            }
            rebuilt.append("@");
        }
        rebuilt.append(table.slice(component::host, text));
        if (table.has(component::port, n)) {
            rebuilt.append(":").append(table.slice(component::port, text));
        }
        EXPECT_EQ(rebuilt.substr(table.range(component::authority, n).begin), table.slice(component::authority, text));
    }
    rebuilt.append(table.slice(component::path, text));
    if (table.has(component::query, n)) {
        rebuilt.append("?").append(table.slice(component::query, text));
    }
    if (table.has(component::fragment, n)) {
        rebuilt.append("#").append(table.slice(component::fragment, text));
    }
    EXPECT_EQ(rebuilt, text);

    // Each component, on its own, passes the check that setting it would make.
    for (const component c : all_components) {
        if (table.has(c, n)) {
            EXPECT_TRUE(validate_component(c, table.slice(c, text)).has_value())
                << static_cast<int>(c) << " " << table.slice(c, text);
        }
    }
}

TEST(detail_parser, generated_inputs_agree_across_grammars_and_round_trip) {
    constexpr std::string_view alphabet = "a1v.:/?#@[]%Ff &=-";
    std::mt19937 random{20261208}; // NOLINT(bugprone-random-generator-seed): the same texts on every run
    std::uniform_int_distribution<std::size_t> length_of(0, 14);
    std::uniform_int_distribution<std::size_t> byte_of(0, alphabet.size() - 1);
    std::size_t successes = 0;
    for (int round = 0; round < 200'000; ++round) {
        std::string text(length_of(random), ' ');
        for (char& c : text) {
            c = alphabet[byte_of(random)];
        }
        SCOPED_TRACE(text);
        const auto reference = parse_offsets(text);
        const auto as_uri = parse_offsets(text, grammar::uri);
        const auto as_relative = parse_offsets(text, grammar::relative_ref);
        if (!reference) {
            // The only errors of the URI reference grammar, the length aside.
            constexpr std::array<error, 5> possible{error::invalid_character, error::invalid_percent_encoding,
                error::invalid_ip_literal, error::invalid_port, error::colon_in_first_segment};
            EXPECT_NE(std::ranges::find(possible, reference.error()), possible.end());
            EXPECT_FALSE(as_uri.has_value() && as_relative.has_value());
            continue;
        }
        ++successes;
        check_table(text, *reference);
        if (reference->has(component::scheme, text.size())) {
            EXPECT_EQ(as_uri, reference);
            EXPECT_EQ(error_of(as_relative), error::scheme_not_allowed);
        } else {
            EXPECT_EQ(as_relative, reference);
            EXPECT_FALSE(as_uri.has_value());
        }
        const auto as_absolute = parse_offsets(text, grammar::absolute_uri);
        if (as_uri && !reference->has(component::fragment, text.size())) {
            EXPECT_EQ(as_absolute, reference);
        } else {
            EXPECT_FALSE(as_absolute.has_value());
        }
    }
    EXPECT_GT(successes, 1000U);
}

// Component validation (design section 6)

TEST(detail_parser, validate_scheme) {
    EXPECT_EQ(error_of(validate_component(component::scheme, "")), error::missing_scheme);
    EXPECT_EQ(error_of(validate_component(component::scheme, "1a")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::scheme, "a b")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::scheme, "a:")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::scheme, "a%41")), error::invalid_character);
    EXPECT_TRUE(validate_component(component::scheme, "a+-.1Z").has_value());
}

TEST(detail_parser, validate_authority) {
    const auto check = [](std::string_view value) -> std::optional<error> {
        return error_of(validate_component(component::authority, value));
    };
    EXPECT_EQ(check(""), std::nullopt);
    EXPECT_EQ(check("u:p@h:80"), std::nullopt);
    EXPECT_EQ(check("[::1]:"), std::nullopt);
    EXPECT_EQ(check("[v1.x]"), std::nullopt);
    EXPECT_EQ(check("h/x"), error::invalid_character);
    EXPECT_EQ(check("h?x"), error::invalid_character);
    EXPECT_EQ(check("h#"), error::invalid_character);
    EXPECT_EQ(check("u/v@h"), error::invalid_character);
    EXPECT_EQ(check("[::1]/"), error::invalid_character);
    EXPECT_EQ(check("h:x"), error::invalid_port);
    EXPECT_EQ(check("h:1/"), error::invalid_port);
    EXPECT_EQ(check("u@h@x"), error::invalid_character);
    EXPECT_EQ(check("[::1"), error::invalid_ip_literal);
    EXPECT_EQ(check("[::1/]"), error::invalid_ip_literal);
    EXPECT_EQ(check("h:x y@z"), error::invalid_character);
}

TEST(detail_parser, split_authority_gives_the_ranges_of_the_parts) {
    using uripp::detail::authority_split;
    using uripp::detail::split_authority;
    using uripp::detail::text_range;
    const auto range = [](std::size_t begin, std::size_t end) -> text_range {
        return text_range{.begin = begin, .end = end};
    };
    const auto split = [](std::string_view value) -> authority_split {
        const auto parts = split_authority(value);
        EXPECT_TRUE(parts.has_value()) << value;
        return parts.value_or(authority_split{});
    };

    const authority_split full = split("u:p@h:80");
    EXPECT_EQ(full.user, range(0, 1));
    EXPECT_EQ(full.password, range(2, 3));
    EXPECT_EQ(full.host, range(4, 5));
    EXPECT_EQ(full.port, range(6, 8));

    const authority_split bare = split("h");
    EXPECT_FALSE(bare.user.has_value());
    EXPECT_FALSE(bare.password.has_value());
    EXPECT_EQ(bare.host, range(0, 1));
    EXPECT_FALSE(bare.port.has_value());

    const authority_split empty_parts = split(":@:");
    EXPECT_EQ(empty_parts.user, range(0, 0));
    EXPECT_EQ(empty_parts.password, range(1, 1));
    EXPECT_EQ(empty_parts.host, range(2, 2));
    EXPECT_EQ(empty_parts.port, range(3, 3));

    const authority_split ipv6 = split("u@[::1]:");
    EXPECT_EQ(ipv6.user, range(0, 1));
    EXPECT_FALSE(ipv6.password.has_value());
    EXPECT_EQ(ipv6.host, range(2, 7));
    EXPECT_EQ(ipv6.port, range(8, 8));

    EXPECT_EQ(split("").host, range(0, 0));
}

TEST(detail_parser, split_authority_agrees_with_parsing) {
    using uripp::detail::split_authority;
    for (const std::string_view authority :
        {"", "h", "u@h", "u:p@h", ":@", "h:", "h:8", "[::1]", "u:p:q@[v1.x]:1", "1.2.3.4:80", "%41@%42"}) {
        const std::string text = "s://" + std::string{authority} + "/p";
        const auto table = parse_offsets(text);
        const auto parts = split_authority(authority);
        ASSERT_TRUE(table.has_value() && parts.has_value()) << authority;
        const auto shifted = [](const auto& range) -> std::optional<uripp::detail::text_range> {
            return uripp::detail::text_range{.begin = range.begin + 4, .end = range.end + 4};
        };
        const auto expected = [&](component c) -> std::optional<uripp::detail::text_range> {
            if (!table->has(c, text.size())) {
                return std::nullopt;
            }
            return table->range(c, text.size());
        };
        SCOPED_TRACE(authority);
        EXPECT_EQ(parts->user.and_then(shifted), expected(component::user));
        EXPECT_EQ(parts->password.and_then(shifted), expected(component::password));
        EXPECT_EQ(shifted(parts->host), expected(component::host));
        EXPECT_EQ(parts->port.and_then(shifted), expected(component::port));
    }
}

TEST(detail_parser, split_authority_fails_as_validation_does) {
    using uripp::detail::split_authority;
    for (const std::string_view value : {"h/x", "h?x", "u/v@h", "h:x", "[::1", "u@h@x", "[::1]x"}) {
        EXPECT_EQ(error_of(split_authority(value)), error_of(validate_component(component::authority, value))) << value;
        EXPECT_FALSE(split_authority(value).has_value()) << value;
    }
}

TEST(detail_parser, validate_userinfo_user_and_password) {
    EXPECT_TRUE(validate_component(component::userinfo, "u:p%41").has_value());
    EXPECT_EQ(error_of(validate_component(component::userinfo, "u@")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::userinfo, "%zz")), error::invalid_percent_encoding);
    EXPECT_TRUE(validate_component(component::user, "u%3A").has_value());
    EXPECT_EQ(error_of(validate_component(component::user, "u:p")), error::invalid_character);
    EXPECT_TRUE(validate_component(component::password, "p:q").has_value());
    EXPECT_EQ(error_of(validate_component(component::password, "p@")), error::invalid_character);
}

TEST(detail_parser, validate_host) {
    const auto check = [](std::string_view value) -> std::optional<error> {
        return error_of(validate_component(component::host, value));
    };
    EXPECT_EQ(check(""), std::nullopt);
    EXPECT_EQ(check("a.b%41"), std::nullopt);
    EXPECT_EQ(check("1.2.3.4"), std::nullopt);
    EXPECT_EQ(check("[::1]"), std::nullopt);
    EXPECT_EQ(check("[v1.x]"), std::nullopt);
    EXPECT_EQ(check("a:1"), error::invalid_character);
    EXPECT_EQ(check("a["), error::invalid_character);
    EXPECT_EQ(check("[::1]x"), error::invalid_character);
    EXPECT_EQ(check("[::1]]"), error::invalid_character);
    EXPECT_EQ(check("[::1]:80"), error::invalid_character);
    EXPECT_EQ(check("[::1"), error::invalid_ip_literal);
    EXPECT_EQ(check("[]"), error::invalid_ip_literal);
    EXPECT_EQ(check("[x]"), error::invalid_ip_literal);
    EXPECT_EQ(check("%2"), error::invalid_percent_encoding);
}

TEST(detail_parser, validate_port_path_query_and_fragment) {
    EXPECT_TRUE(validate_component(component::port, "").has_value());
    EXPECT_TRUE(validate_component(component::port, "080").has_value());
    EXPECT_EQ(error_of(validate_component(component::port, "8a")), error::invalid_port);
    EXPECT_EQ(error_of(validate_component(component::port, "%38")), error::invalid_port);

    // A path is checked without its context: the legality prefix fixes these.
    for (const std::string_view path : {"", "a:b", "//x", "x", "/a/./b", "%2F"}) {
        EXPECT_TRUE(validate_component(component::path, path).has_value()) << path;
    }
    EXPECT_EQ(error_of(validate_component(component::path, "/a b")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::path, "a?b")), error::invalid_character);
    EXPECT_EQ(error_of(validate_component(component::path, "%")), error::invalid_percent_encoding);

    EXPECT_TRUE(validate_component(component::query, "a?/b=c&d").has_value());
    EXPECT_EQ(error_of(validate_component(component::query, "a#")), error::invalid_character);
    EXPECT_TRUE(validate_component(component::fragment, "a?/").has_value());
    EXPECT_EQ(error_of(validate_component(component::fragment, "#")), error::invalid_character);
}

} // namespace
