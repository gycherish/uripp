#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <vector>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::query_rules;
using uripp::reference_kind;
using uripp::scheme_table;
using uripp::uri_view;
using uripp_test::error_of;

using port_result = uripp::result<std::optional<std::uint16_t>>;

/// The view of text that must parse; the empty view when it does not.
auto view_of(std::string_view text) -> uri_view {
    const uripp::result<uri_view> view = uripp::parse(text);
    EXPECT_TRUE(view.has_value()) << text << ": " << ::testing::PrintToString(error_of(view));
    return view ? *view : uri_view{};
}

// The view

TEST(uri_view, default_view_is_the_empty_relative_reference) {
    const uri_view empty;
    EXPECT_TRUE(empty.text().empty());
    EXPECT_EQ(empty, view_of(""));
    EXPECT_EQ(uripp::detail::access::offsets_of(empty), uripp::detail::offset_table{});
    EXPECT_EQ(empty.reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(empty.host_kind(), host_kind::none);
    EXPECT_FALSE(empty.has_scheme() || empty.has_authority() || empty.has_query() || empty.has_fragment());
    EXPECT_TRUE(empty.path().empty());
}

TEST(uri_view, view_is_a_trivially_copyable_text_and_offset_table) {
    static_assert(std::is_trivially_copyable_v<uri_view>);
    static_assert(sizeof(uri_view) == sizeof(std::string_view) + sizeof(uripp::detail::offset_table));
    const uri_view view = view_of("http://u@h:1/p?q#f");
    const uri_view copy = view;
    EXPECT_EQ(copy.text().data(), view.text().data());
    EXPECT_EQ(copy.user(), "u");
}

TEST(uri_view, internal_constructor_and_offsets_of) {
    constexpr std::string_view text = "http://u:p@h:80/a?q#f";
    const uri_view view = view_of(text);
    const uripp::detail::offset_table offsets = uripp::detail::access::offsets_of(view);
    EXPECT_EQ(offsets, *uripp::detail::parse_offsets(text));
    const auto rebuilt = uripp::detail::access::construct<uri_view>(text, offsets);
    EXPECT_EQ(rebuilt, view);
    EXPECT_EQ(rebuilt.password(), "p");
    EXPECT_EQ(uripp::detail::access::offsets_of(rebuilt), offsets);
}

TEST(uri_view, only_the_default_constructor_is_public) {
    static_assert(std::is_nothrow_default_constructible_v<uri_view>);
    static_assert(!std::is_constructible_v<uri_view, std::string_view, const uripp::detail::offset_table&>);
    static_assert(!std::is_constructible_v<uri_view, std::string_view>);
}

// Components

/// The components of a reference; a missing one is nothing.
struct parts {
    std::optional<std::string_view> scheme{};
    std::optional<std::string_view> authority{};
    std::optional<std::string_view> userinfo{};
    std::optional<std::string_view> user{};
    std::optional<std::string_view> password{};
    std::optional<std::string_view> host{};
    host_kind kind{host_kind::none};
    std::optional<std::string_view> port{};
    std::string_view path{};
    std::optional<std::string_view> query{};
    std::optional<std::string_view> fragment{};
};

/// The original form when the component exists, or nothing.
auto present(bool exists, std::string_view original) -> std::optional<std::string_view> {
    if (!exists) {
        EXPECT_TRUE(original.empty()) << "a missing component is empty";
        return std::nullopt;
    }
    return original;
}

auto expect_parts(std::string_view text, const parts& expected) -> void {
    SCOPED_TRACE(text);
    const uri_view view = view_of(text);
    EXPECT_EQ(present(view.has_scheme(), view.scheme()), expected.scheme);
    EXPECT_EQ(present(view.has_authority(), view.authority()), expected.authority);
    EXPECT_EQ(present(view.has_userinfo(), view.userinfo()), expected.userinfo);
    EXPECT_EQ(present(view.has_user(), view.user()), expected.user);
    EXPECT_EQ(present(view.has_password(), view.password()), expected.password);
    EXPECT_EQ(present(view.has_host(), view.host()), expected.host);
    EXPECT_EQ(view.host_kind(), expected.kind);
    EXPECT_EQ(present(view.has_port(), view.port()), expected.port);
    EXPECT_EQ(view.path(), expected.path);
    EXPECT_EQ(present(view.has_query(), view.query()), expected.query);
    EXPECT_EQ(present(view.has_fragment(), view.fragment()), expected.fragment);
}

TEST(uri_view, decomposition_examples) {
    expect_parts("https://user:pw@example.com:8443/a/b?x=1#top",
        {
            .scheme = "https",
            .authority = "user:pw@example.com:8443",
            .userinfo = "user:pw",
            .user = "user",
            .password = "pw",
            .host = "example.com",
            .kind = host_kind::name,
            .port = "8443",
            .path = "/a/b",
            .query = "x=1",
            .fragment = "top",
        });
    expect_parts("ldap://[2001:db8::7]/c=GB?objectClass?one",
        {
            .scheme = "ldap",
            .authority = "[2001:db8::7]",
            .host = "[2001:db8::7]",
            .kind = host_kind::ipv6,
            .path = "/c=GB",
            .query = "objectClass?one",
        });
    expect_parts("qemu+ssh://root@10.0.0.1:22/system?socket=/run/x",
        {
            .scheme = "qemu+ssh",
            .authority = "root@10.0.0.1:22",
            .userinfo = "root",
            .user = "root",
            .host = "10.0.0.1",
            .kind = host_kind::ipv4,
            .port = "22",
            .path = "/system",
            .query = "socket=/run/x",
        });
    expect_parts(
        "qemu:///system", {.scheme = "qemu", .authority = "", .host = "", .kind = host_kind::name, .path = "/system"});
    expect_parts("file:///etc/hosts",
        {.scheme = "file", .authority = "", .host = "", .kind = host_kind::name, .path = "/etc/hosts"});
    expect_parts("mailto:a@example.org", {.scheme = "mailto", .path = "a@example.org"});
    expect_parts("urn:isbn:0451450523", {.scheme = "urn", .path = "isbn:0451450523"});
    expect_parts("http://0x7f.1:/?#",
        {
            .scheme = "http",
            .authority = "0x7f.1:",
            .host = "0x7f.1",
            .kind = host_kind::name,
            .port = "",
            .path = "/",
            .query = "",
            .fragment = "",
        });
    expect_parts("//h/p", {.authority = "h", .host = "h", .kind = host_kind::name, .path = "/p"});
    expect_parts("../x?y#z", {.path = "../x", .query = "y", .fragment = "z"});
    expect_parts("", {});
}

TEST(uri_view, empty_components_exist) {
    expect_parts("//@h", {.authority = "@h", .userinfo = "", .user = "", .host = "h", .kind = host_kind::name});
    expect_parts("//u:@h",
        {.authority = "u:@h", .userinfo = "u:", .user = "u", .password = "", .host = "h", .kind = host_kind::name});
    expect_parts("//u:p:q@h",
        {.authority = "u:p:q@h",
            .userinfo = "u:p:q",
            .user = "u",
            .password = "p:q",
            .host = "h",
            .kind = host_kind::name});
    expect_parts("//h:/", {.authority = "h:", .host = "h", .kind = host_kind::name, .port = "", .path = "/"});
    expect_parts("http://a/?",
        {.scheme = "http", .authority = "a", .host = "a", .kind = host_kind::name, .path = "/", .query = ""});
    expect_parts("http://a/", {.scheme = "http", .authority = "a", .host = "a", .kind = host_kind::name, .path = "/"});
    expect_parts("#", {.fragment = ""});
    expect_parts("?", {.query = ""});
}

TEST(uri_view, decoded_forms_decode_each_percent_encoding_once) {
    const uri_view view = view_of("http://us%65r:p%40ss@h/a%2Fb%20c+d/%2541?x=%26+y#f%23");
    EXPECT_EQ(view.decoded_userinfo(), "user:p@ss");
    EXPECT_EQ(view.decoded_user(), "user");
    EXPECT_EQ(view.decoded_password(), "p@ss");
    EXPECT_EQ(view.decoded_path(), "/a/b c+d/%41");
    EXPECT_EQ(view.decoded_query(), "x=&+y");
    EXPECT_EQ(view.decoded_fragment(), "f#");
    EXPECT_EQ(view.userinfo(), "us%65r:p%40ss");
}

TEST(uri_view, decoded_forms_of_missing_components_are_empty) {
    const uri_view view = view_of("a:");
    EXPECT_EQ(view.decoded_userinfo(), "");
    EXPECT_EQ(view.decoded_user(), "");
    EXPECT_EQ(view.decoded_password(), "");
    EXPECT_EQ(view.decoded_path(), "");
    EXPECT_EQ(view.decoded_query(), "");
    EXPECT_EQ(view.decoded_fragment(), "");
}

TEST(uri_view, decoded_path_cannot_tell_a_slash_from_percent_2f_but_segments_can) {
    const uri_view a = view_of("/a/b");
    const uri_view b = view_of("/a%2Fb");
    EXPECT_EQ(a.decoded_path(), b.decoded_path());
    EXPECT_EQ(a.segments().size(), 2U);
    EXPECT_EQ(b.segments().size(), 1U);
    auto decoded = b.segments().decoded();
    EXPECT_EQ(std::vector<std::string>(decoded.begin(), decoded.end()), std::vector<std::string>{"a/b"});
}

TEST(uri_view, reference_kinds) {
    EXPECT_EQ(view_of("http://h/").reference_kind(), reference_kind::uri);
    EXPECT_EQ(view_of("a:b").reference_kind(), reference_kind::uri);
    EXPECT_EQ(view_of("C:/x").reference_kind(), reference_kind::uri);
    EXPECT_EQ(view_of("//h/p").reference_kind(), reference_kind::network_path);
    EXPECT_EQ(view_of("//").reference_kind(), reference_kind::network_path);
    EXPECT_EQ(view_of("/a//b").reference_kind(), reference_kind::absolute_path);
    EXPECT_EQ(view_of("/").reference_kind(), reference_kind::absolute_path);
    EXPECT_EQ(view_of("a/b").reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(view_of("./1a:b").reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(view_of("../x?y").reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(view_of("?q").reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(view_of("#f").reference_kind(), reference_kind::relative_path);
    EXPECT_EQ(view_of("").reference_kind(), reference_kind::relative_path);
}

// Ports

auto port_number_of(std::string_view text) -> port_result { return view_of(text).port_number(); }

auto port_value(std::uint16_t value) -> port_result { return std::optional<std::uint16_t>{value}; }

TEST(uri_view, port_numbers) {
    EXPECT_EQ(port_number_of("http://h/"), port_result{std::nullopt});
    EXPECT_EQ(port_number_of("http://h:/"), port_result{std::nullopt});
    EXPECT_EQ(port_number_of("a:b"), port_result{std::nullopt});
    EXPECT_EQ(port_number_of("http://h:80/"), port_value(80));
    EXPECT_EQ(port_number_of("http://h:0080/"), port_value(80));
    EXPECT_EQ(port_number_of("http://h:0/"), port_value(0));
    EXPECT_EQ(port_number_of("http://h:000"), port_value(0));
    EXPECT_EQ(port_number_of("http://h:65535"), port_value(65535));
    EXPECT_EQ(port_number_of("//h:0000065535"), port_value(65535));
    EXPECT_EQ(port_number_of("http://[::1]:8080/"), port_value(8080));
}

TEST(uri_view, port_above_65535_is_out_of_range) {
    EXPECT_EQ(error_of(port_number_of("http://h:65536/")), error::port_out_of_range);
    EXPECT_EQ(error_of(port_number_of("http://h:99999/")), error::port_out_of_range);
    EXPECT_EQ(error_of(port_number_of("http://h:100000/")), error::port_out_of_range);
    EXPECT_EQ(error_of(port_number_of("http://h:0065536/")), error::port_out_of_range);
    EXPECT_EQ(error_of(port_number_of("http://u@h:000100000/")), error::port_out_of_range);
    // The original form stays readable.
    EXPECT_EQ(view_of("http://h:65536/").port(), "65536");
}

TEST(uri_view, port_with_thousands_of_digits) {
    const std::string nines = "http://h:" + std::string(5000, '9') + "/";
    EXPECT_EQ(error_of(port_number_of(nines)), error::port_out_of_range);
    const std::string zeros = "http://h:" + std::string(5000, '0') + "443/";
    EXPECT_EQ(port_number_of(zeros), port_value(443));
    const std::string max = "http://h:" + std::string(5000, '0') + "65535";
    EXPECT_EQ(port_number_of(max), port_value(65535));
}

TEST(uri_view, effective_port_uses_the_builtin_scheme_table) {
    EXPECT_EQ(view_of("http://h/").effective_port(), port_value(80));
    EXPECT_EQ(view_of("HTTPS://h/").effective_port(), port_value(443));
    EXPECT_EQ(view_of("ftp://h/").effective_port(), port_value(21));
    EXPECT_EQ(view_of("ws://h/").effective_port(), port_value(80));
    EXPECT_EQ(view_of("wss://h/").effective_port(), port_value(443));
    EXPECT_EQ(view_of("http://h:8080/").effective_port(), port_value(8080));
    EXPECT_EQ(view_of("http://h:/").effective_port(), port_value(80));
    EXPECT_EQ(view_of("http:x").effective_port(), port_value(80));
    EXPECT_EQ(view_of("foo://h/").effective_port(), port_result{std::nullopt});
    EXPECT_EQ(view_of("//h/").effective_port(), port_result{std::nullopt});
    EXPECT_EQ(view_of("//h:7/").effective_port(), port_value(7));
    EXPECT_EQ(error_of(view_of("http://h:65536/").effective_port()), error::port_out_of_range);
}

TEST(uri_view, effective_port_with_a_scheme_table) {
    scheme_table table = scheme_table::builtin();
    table.set("foo", {.default_port = std::uint16_t{1234}});
    EXPECT_TRUE(table.erase("http"));
    EXPECT_EQ(view_of("FOO://h/").effective_port(table), port_value(1234));
    EXPECT_EQ(view_of("http://h/").effective_port(table), port_result{std::nullopt});
    EXPECT_EQ(view_of("https://h/").effective_port(table), port_value(443));
    EXPECT_EQ(view_of("foo://h:1/").effective_port(table), port_value(1));
    EXPECT_EQ(view_of("//h/").effective_port(table), port_result{std::nullopt});
    EXPECT_EQ(view_of("foo://h/").effective_port(scheme_table{}), port_result{std::nullopt});
    EXPECT_EQ(error_of(view_of("foo://h:70000/").effective_port(table)), error::port_out_of_range);
}

// Hosts

TEST(uri_view, host_kinds_follow_the_parse_whatever_the_scheme) {
    EXPECT_EQ(view_of("foo://192.0.2.1/").host_kind(), host_kind::ipv4);
    EXPECT_EQ(view_of("//[::1]").host_kind(), host_kind::ipv6);
    EXPECT_EQ(view_of("//[v7.x]").host_kind(), host_kind::ipvfuture);
    EXPECT_EQ(view_of("http://0x7f.1/").host_kind(), host_kind::name);
    EXPECT_EQ(view_of("http://2130706433/").host_kind(), host_kind::name);
    EXPECT_EQ(view_of("http://1.2.3.04/").host_kind(), host_kind::name);
    EXPECT_EQ(view_of("http:///x").host_kind(), host_kind::name);
    EXPECT_EQ(view_of("mailto:a@b").host_kind(), host_kind::none);
}

TEST(uri_view, ipv4_host) {
    const uri_view view = view_of("http://192.0.2.1:80/");
    const std::array<std::uint8_t, 4> bytes{192, 0, 2, 1};
    EXPECT_EQ(view.host_ipv4().transform(&uripp::ipv4_address::bytes), bytes);
    EXPECT_EQ(view.host_ipv4().transform(&uripp::ipv4_address::to_uint), 0xC0000201U);
    EXPECT_FALSE(view.host_ipv6().has_value());
    EXPECT_FALSE(view.host_ipvfuture().has_value());
    EXPECT_EQ(view.host_address(), "192.0.2.1");
}

TEST(uri_view, ipv6_host) {
    const uri_view view = view_of("http://[2001:DB8::7]:443/");
    const std::array<std::uint8_t, 16> bytes{0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7};
    EXPECT_EQ(view.host_ipv6().transform(&uripp::ipv6_address::bytes), bytes);
    EXPECT_EQ(view.host_ipv6().transform(&uripp::ipv6_address::to_string), "2001:db8::7");
    EXPECT_EQ(
        view_of("//[::ffff:192.0.2.1]").host_ipv6().transform(&uripp::ipv6_address::to_string), "::ffff:192.0.2.1");
    EXPECT_FALSE(view.host_ipv4().has_value());
    EXPECT_EQ(view.host(), "[2001:DB8::7]");
    EXPECT_EQ(view.host_address(), "2001:DB8::7");
}

TEST(uri_view, ipvfuture_host) {
    constexpr std::string_view text = "http://[v1F.a:b!]/";
    const uri_view view = view_of(text);
    const std::optional<uripp::ipvfuture> parts = view.host_ipvfuture();
    EXPECT_TRUE(parts.has_value());
    if (parts.has_value()) { // clang-tidy does not take ASSERT_TRUE as a check of the optional
        EXPECT_EQ(parts->version, "1F");
        EXPECT_EQ(parts->address, "a:b!");
        EXPECT_EQ(parts->version.data(), text.data() + 9); // it refers to the text
    }
    EXPECT_EQ(view.host_address(), "v1F.a:b!");
    EXPECT_FALSE(view.host_ipv6().has_value());
}

TEST(uri_view, host_address_is_the_host_except_for_ip_literals) {
    EXPECT_EQ(view_of("http://example.com/").host_address(), "example.com");
    EXPECT_EQ(view_of("http://%5B%3A%3A1%5D/").host_address(), "%5B%3A%3A1%5D");
    EXPECT_EQ(view_of("http:///").host_address(), "");
    EXPECT_EQ(view_of("a:b").host_address(), "");
    EXPECT_FALSE(view_of("http://example.com/").host_ipv4().has_value());
}

TEST(uri_view, decoded_host) {
    EXPECT_EQ(view_of("http://ex%61mple.com/").decoded_host(), uripp::result<std::string>{"example.com"});
    EXPECT_EQ(view_of("http://%C3%A9.fr/").decoded_host(), uripp::result<std::string>{"\xC3\xA9.fr"});
    EXPECT_EQ(view_of("http://a+b/").decoded_host(), uripp::result<std::string>{"a+b"});
    EXPECT_EQ(view_of("http://[::1]/").decoded_host(), uripp::result<std::string>{"[::1]"});
    EXPECT_EQ(view_of("http://[v1.x]/").decoded_host(), uripp::result<std::string>{"[v1.x]"});
    EXPECT_EQ(view_of("http://1.2.3.4/").decoded_host(), uripp::result<std::string>{"1.2.3.4"});
    EXPECT_EQ(view_of("http:///").decoded_host(), uripp::result<std::string>{""});
    EXPECT_EQ(view_of("a:b").decoded_host(), uripp::result<std::string>{""});
}

TEST(uri_view, decoded_host_rejects_delimiters_and_control_bytes) {
    constexpr std::string_view forbidden = "/\\?#@:[]%";
    for (unsigned int b = 0; b < 256; ++b) {
        const auto byte = static_cast<char>(b);
        const std::string text = std::format("http://u@a%{:02X}/", b);
        SCOPED_TRACE(text);
        const uripp::result<std::string> decoded = view_of(text).decoded_host();
        if (b <= 0x20 || b == 0x7F || forbidden.contains(byte)) {
            EXPECT_EQ(error_of(decoded), error::delimiter_in_decoded_host);
        } else {
            EXPECT_EQ(decoded, (uripp::result<std::string>{std::string{'a', byte}}));
        }
    }
}

TEST(uri_view, decoded_host_rejects_a_forbidden_byte_anywhere) {
    const uri_view view = view_of("http://u:p@%41%2Fb%3A/");
    EXPECT_EQ(error_of(view.decoded_host()), error::delimiter_in_decoded_host);
    EXPECT_EQ(view.host(), "%41%2Fb%3A"); // the original form stays readable
    EXPECT_EQ(error_of(view_of("//%0d%0a").decoded_host()), error::delimiter_in_decoded_host);
}

// Segments and parameters

TEST(uri_view, segments_of_the_path) {
    constexpr std::string_view text = "http://h/a/b%2F//c?x";
    const uri_view view = view_of(text);
    const uripp::segments_view segments = view.segments();
    EXPECT_TRUE(segments.is_absolute());
    const std::vector<std::string_view> raw(segments.begin(), segments.end());
    EXPECT_EQ(raw, (std::vector<std::string_view>{"a", "b%2F", "", "c"}));
    EXPECT_EQ(segments[2].data(), text.data() + 16);
    auto decoded = segments.decoded();
    EXPECT_EQ(std::vector<std::string>(decoded.begin(), decoded.end()), (std::vector<std::string>{"a", "b/", "", "c"}));
    EXPECT_TRUE(view_of("http://h").segments().empty());
    EXPECT_FALSE(view_of("a/b").segments().is_absolute());
}

TEST(uri_view, params_of_the_query) {
    const uri_view view = view_of("http://h/?a=1&b=x+y;c=%33&a");
    const uripp::params_view params = view.params();
    EXPECT_EQ(params.size(), 3U);
    EXPECT_EQ(params[1].value(), "x+y;c=%33");
    EXPECT_EQ(params[1].decoded_value(), "x+y;c=3");
    EXPECT_EQ(params[0].text().data(), view.query().data());
    const uripp::params_view forms = view.params({.semicolon_separator = true, .plus_as_space = true});
    EXPECT_EQ(forms.size(), 4U);
    EXPECT_EQ(forms[1].decoded_value(), "x y");
    EXPECT_EQ(forms.find("c")->decoded_value(), "3");
    EXPECT_TRUE(view.params({.case_insensitive_keys = true}).contains("A"));
    EXPECT_TRUE(view_of("http://h/").params().empty());
    EXPECT_TRUE(view_of("http://h/?").params().empty());
    EXPECT_TRUE(view_of("http://h/?#a=b").params().empty());
}

TEST(uri_view, too_many_params_beyond_the_limit) {
    const uri_view view = view_of("http://h/?a&b&c#d");
    EXPECT_EQ(error_of(view.params({.max_params = 2}).to_vector()), error::too_many_params);
    const auto all = view.params({.max_params = 3}).to_vector();
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->size(), 3U);
}

// Serialization

TEST(uri_view, display_text_hides_the_password) {
    EXPECT_EQ(view_of("http://u:secret@h/").display_text(), "http://u@h/");
    EXPECT_EQ(view_of("http://u:@h/").display_text(), "http://u@h/");
    EXPECT_EQ(view_of("//u:p:q@h:1/?q#f").display_text(), "//u@h:1/?q#f");
    EXPECT_EQ(view_of("http://:p@h").display_text(), "http://@h");
    EXPECT_EQ(view_of("http://u@h/").display_text(), "http://u@h/");
    EXPECT_EQ(view_of("http://h/p?u:p@x#u:p@y").display_text(), "http://h/p?u:p@x#u:p@y");
    EXPECT_EQ(view_of("").display_text(), "");
}

TEST(uri_view, output_stream_writes_the_whole_text) {
    std::ostringstream os;
    os << view_of("http://u:secret@h/") << '|' << uri_view{};
    EXPECT_EQ(os.str(), "http://u:secret@h/|");
}

TEST(uri_view, format_takes_the_format_specification_of_a_string) {
    static_assert(std::formattable<uri_view, char>);
    const uri_view view = view_of("http://u:p@h/");
    EXPECT_EQ(std::format("{}", view), "http://u:p@h/");
    EXPECT_EQ(std::format("[{:>16}]", view), "[   http://u:p@h/]");
    EXPECT_EQ(std::format("[{:*<15}]", view), "[http://u:p@h/**]");
    EXPECT_EQ(std::format("[{:^17.4}]", view), "[      http       ]");
    EXPECT_EQ(std::format("{0} {0}", uri_view{}), " ");
}

// Equality, order and hash

TEST(uri_view, equality_and_order_compare_the_text_byte_by_byte) {
    const std::string a1 = "http://a/";
    const std::string a2 = "http://a/";
    EXPECT_EQ(view_of(a1), view_of(a2));
    EXPECT_NE(view_of(a1), view_of("HTTP://a/"));
    EXPECT_NE(view_of(a1), view_of("http://a"));
    EXPECT_NE(view_of("http://%61/"), view_of(a1)); // no normalization
    EXPECT_EQ(view_of("HTTP://a/") <=> view_of(a1), std::strong_ordering::less);
    EXPECT_EQ(view_of("http://a") <=> view_of(a1), std::strong_ordering::less);
    EXPECT_EQ(view_of("http://b/") <=> view_of(a1), std::strong_ordering::greater);
    EXPECT_EQ(view_of(a1) <=> view_of(a2), std::strong_ordering::equal);
    // A URI and a relative reference compare by the same rule.
    EXPECT_LT(view_of("/a"), view_of("a:b"));
    EXPECT_LT(view_of(""), view_of("/"));
}

TEST(uri_view, hash_is_the_hash_of_the_text) {
    const std::string a1 = "http://a/?x#y";
    const std::string a2 = "http://a/?x#y";
    const std::hash<uri_view> hash;
    EXPECT_EQ(hash(view_of(a1)), std::hash<std::string_view>{}(a1));
    EXPECT_EQ(hash(view_of(a1)), hash(view_of(a2)));
    std::unordered_set<uri_view> set{view_of(a1), view_of("http://a/"), view_of("")};
    EXPECT_EQ(set.size(), 3U);
    EXPECT_TRUE(set.contains(view_of(a2)));
    EXPECT_FALSE(set.contains(view_of("http://A/")));
}

} // namespace
