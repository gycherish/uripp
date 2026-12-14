#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <functional>
#include <new>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::result;
using uripp::uri;
using uripp::uri_view;
using uripp_test::after;
using uripp_test::allocations_since;
using uripp_test::consistent;
using uripp_test::error_of;
using uripp_test::failure;
using uripp_test::spare;
using uripp_test::tight;

static_assert(std::is_same_v<decltype(std::declval<uri&>().segments()), uripp::segments_ref>);
static_assert(std::is_same_v<decltype(std::declval<const uri&>().segments()), uripp::segments_view>);
static_assert(std::is_same_v<decltype(std::declval<uri&>().params()), uripp::params_ref>);
static_assert(std::is_same_v<decltype(std::declval<uri&>().params(uripp::query_rules{})), uripp::params_ref>);
static_assert(std::is_same_v<decltype(std::declval<const uri&>().params()), uripp::params_view>);
static_assert(std::is_nothrow_default_constructible_v<uri>);
static_assert(std::is_nothrow_move_constructible_v<uri>);
static_assert(std::is_nothrow_move_assignable_v<uri>);
static_assert(!std::is_constructible_v<uri, std::string_view>);
static_assert(!std::is_convertible_v<uri_view, uri>);
static_assert(!std::is_convertible_v<uri, uri_view>);
// The library's internal construction may throw only when it copies the text.
static_assert(noexcept(uripp::detail::access::construct<uri>(
    std::declval<std::string>(), std::declval<const uripp::detail::offset_table&>())));
static_assert(!noexcept(uripp::detail::access::construct<uri>(
    std::declval<const std::string&>(), std::declval<const uripp::detail::offset_table&>())));
static_assert(noexcept(std::declval<uri&>().remove_origin()));
static_assert(noexcept(std::declval<uri&>().clear()));
static_assert(noexcept(std::declval<uri&>().swap(std::declval<uri&>())));
static_assert(std::is_nothrow_swappable_v<uri>);
static_assert(noexcept(std::declval<const uri&>().capacity()));
static_assert(noexcept(std::declval<const uri&>().c_str()));
static_assert(std::is_same_v<decltype(std::declval<uri&>().reserve(1)), result<void>>);
static_assert(std::is_same_v<decltype(uri::from_origin_form(std::declval<uripp::origin_form_view>())), result<uri>>);

/// Whether set_host_ipv6 takes `T`: an IPv4 address converts to an IPv6 one only explicitly.
template <class T>
concept ipv6_settable = requires(uri& u, const T& address) { u.set_host_ipv6(address); };
static_assert(ipv6_settable<uripp::ipv6_address> && !ipv6_settable<uripp::ipv4_address>);

TEST(uri, default_is_the_empty_relative_reference) {
    const uri u;
    EXPECT_EQ(u.text(), "");
    EXPECT_EQ(u.reference_kind(), uripp::reference_kind::relative_path);
    EXPECT_FALSE(u.has_scheme());
    EXPECT_FALSE(u.has_authority());
    EXPECT_EQ(u.view(), uri_view{});
    EXPECT_TRUE(consistent(u));
}

TEST(uri, parse_copies_the_text_and_keeps_the_components) {
    const std::string text = "http://u:p@h:80/a/b?q=1#f";
    const auto u = uri::parse(text);
    ASSERT_TRUE(u.has_value());
    EXPECT_EQ(u->text(), text);
    EXPECT_NE(u->text().data(), text.data());
    EXPECT_EQ(u->password(), "p");
    EXPECT_EQ(u->host_kind(), host_kind::name);
    EXPECT_EQ(u->port_number(), uripp_test::port_value(80));
    EXPECT_TRUE(consistent(*u));
    // A temporary string is fine: the value copies it.
    EXPECT_EQ(uri::parse(std::string{"a/b"})->path(), "a/b");
}

TEST(uri, parse_fails_as_uripp_parse_does) {
    EXPECT_EQ(error_of(uri::parse("a b")), error::invalid_character);
    EXPECT_EQ(error_of(uri::parse("/a", uripp::grammar::uri)), error::missing_scheme);
    EXPECT_EQ(error_of(uri::parse("s:a#f", uripp::grammar::absolute_uri)), error::fragment_not_allowed);
    EXPECT_EQ(
        error_of(uri::parse("abcd", uripp::grammar::uri_reference, {.max_input_length = 3})), error::input_too_long);
}

TEST(uri, from_a_view_copies_its_text_and_table) {
    const uri_view v = uripp::parse("https://[::1]:8/p").value();
    const uri u{v};
    EXPECT_EQ(u.text(), v.text());
    EXPECT_NE(u.text().data(), v.text().data());
    EXPECT_EQ(u, v);
    EXPECT_EQ(u.host_kind(), host_kind::ipv6);
    EXPECT_EQ(uripp::detail::access::offsets_of(u), uripp::detail::access::offsets_of(v));
}

TEST(uri, copy_is_independent) {
    uri a = tight("http://h/a");
    const uri b = a;
    ASSERT_TRUE(a.set_path("/b").has_value());
    EXPECT_EQ(a.text(), "http://h/b");
    EXPECT_EQ(b.text(), "http://h/a");
    uri c;
    c = b;
    EXPECT_EQ(c, b);
    EXPECT_TRUE(consistent(c));
}

TEST(uri, move_leaves_the_source_empty) {
    uri a = tight("http://h/a?q");
    uri b = std::move(a);
    EXPECT_EQ(b.text(), "http://h/a?q");
    EXPECT_TRUE(consistent(b));
    // NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move): the moved-from state is specified
    EXPECT_EQ(a.text(), "");
    EXPECT_FALSE(a.has_authority());
    EXPECT_FALSE(a.has_query());
    EXPECT_TRUE(consistent(a));

    uri c = tight("x");
    c = std::move(b);
    EXPECT_EQ(c.text(), "http://h/a?q");
    EXPECT_EQ(b.text(), "");
    EXPECT_FALSE(b.has_scheme());
    EXPECT_TRUE(consistent(b));
    // NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
}

TEST(uri, copy_assignment_reuses_the_capacity) {
    const uri source = tight("http://example.com/a/b/c/d/e/f/g/h");
    uri target = spare("http://example.com/a/b/c/d/e/f/g/h/i/j/k/l/m/n/o/p/q");
    const allocations_since counter;
    target = source;
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(target, source);
    EXPECT_TRUE(consistent(target));
}

TEST(uri, view_shares_the_text_and_the_components) {
    const uri u = tight("s://u@h/p?q#f");
    const uri_view v = u.view();
    EXPECT_EQ(v.text().data(), u.text().data());
    EXPECT_EQ(v.user(), "u");
    EXPECT_EQ(v.fragment(), "f");
}

TEST(uri, compares_with_values_and_views_by_text) {
    const uri a = tight("http://a/");
    const uri b = tight("http://b/");
    const uri_view va = uripp::parse("http://a/").value();
    EXPECT_EQ(a, tight("http://a/"));
    EXPECT_NE(a, b);
    EXPECT_EQ(a, va);
    EXPECT_EQ(va, a);
    EXPECT_NE(b, va);
    EXPECT_EQ(a <=> b, std::strong_ordering::less);
    EXPECT_EQ(b <=> va, std::strong_ordering::greater);
    EXPECT_EQ(va <=> a, std::strong_ordering::equal);
    // Equivalent but different text is not equal.
    EXPECT_NE(tight("HTTP://a/"), a);
}

TEST(uri, hashes_as_its_view) {
    const uri u = tight("http://h/p");
    EXPECT_EQ(std::hash<uri>{}(u), std::hash<uri_view>{}(u.view()));
    const std::unordered_set<uri> set{tight("a"), tight("b"), tight("a")};
    EXPECT_EQ(set.size(), 2U);
    EXPECT_TRUE(set.contains(tight("b")));
}

TEST(uri, formats_and_streams_its_text) {
    const uri u = tight("http://u:pw@h/");
    EXPECT_EQ(std::format("{}", u), "http://u:pw@h/");
    EXPECT_EQ(std::format("[{:>16}]", u), "[  http://u:pw@h/]");
    std::ostringstream os;
    os << u;
    EXPECT_EQ(os.str(), "http://u:pw@h/");
    EXPECT_EQ(u.display_text(), "http://u@h/");
}

TEST(uri, builds_a_uri_step_by_step) {
    uri u;
    const auto step = [&u](const result<void>& r, std::string_view expected) -> void {
        EXPECT_TRUE(r.has_value());
        EXPECT_EQ(u.text(), expected);
        EXPECT_TRUE(consistent(u));
    };
    step(u.set_host("example.com"), "//example.com");
    step(u.set_scheme("https"), "https://example.com");
    step(u.set_decoded_path("a b/c"), "https://example.com/a%20b/c");
    step(u.set_decoded_query("x=1 2"), "https://example.com/a%20b/c?x=1%202");
    step(u.set_port_number(8443), "https://example.com:8443/a%20b/c?x=1%202");
    step(u.set_decoded_user("a:b"), "https://a%3Ab@example.com:8443/a%20b/c?x=1%202");
    u.remove_authority();
    EXPECT_EQ(u.text(), "https:/a%20b/c?x=1%202");
    step(u.set_path("//x"), "https:/.//x?x=1%202");
    EXPECT_EQ(error_of(u.set_query("a b")), error::invalid_character);
    EXPECT_EQ(u.text(), "https:/.//x?x=1%202");
}

TEST(uri, scheme) {
    EXPECT_EQ(after("//h/p", [](uri& u) -> result<void> { return u.set_scheme("HTTP"); }), "HTTP://h/p");
    EXPECT_EQ(after("a", [](uri& u) -> result<void> { return u.set_scheme("s+v.1-"); }), "s+v.1-:a");
    EXPECT_EQ(after("x:a", [](uri& u) -> result<void> { return u.set_scheme("y"); }), "y:a");
    // A prefix already in the path stays.
    EXPECT_EQ(after("./a:b", [](uri& u) -> result<void> { return u.set_scheme("s"); }), "s:./a:b");
    EXPECT_EQ(failure("a", [](uri& u) -> result<void> { return u.set_scheme(""); }), error::missing_scheme);
    EXPECT_EQ(failure("a", [](uri& u) -> result<void> { return u.set_scheme("1a"); }), error::invalid_character);
    EXPECT_EQ(failure("a", [](uri& u) -> result<void> { return u.set_scheme("a:"); }), error::invalid_character);

    EXPECT_EQ(after("s://h/p", [](uri& u) -> void { u.remove_scheme(); }), "//h/p");
    EXPECT_EQ(after("s:", [](uri& u) -> void { u.remove_scheme(); }), "");
    // Without the scheme, a first segment with ':' needs "./".
    EXPECT_EQ(after("s:a:b/c", [](uri& u) -> void { u.remove_scheme(); }), "./a:b/c");
    EXPECT_EQ(after("a", [](uri& u) -> void { u.remove_scheme(); }), "a");
}

TEST(uri, authority) {
    const auto set = [](std::string_view authority) -> auto {
        return [authority](uri& u) -> result<void> { return u.set_authority(authority); };
    };
    EXPECT_EQ(after("http:/p", set("u:p@h:8")), "http://u:p@h:8/p");
    EXPECT_EQ(after("http:/p", set("")), "http:///p");
    EXPECT_EQ(after("a", set("h")), "//h/a");
    EXPECT_EQ(after("//old:1/p", set("[::1]")), "//[::1]/p");
    uri u = tight("http://x@y:1/");
    ASSERT_TRUE(u.set_authority("u@[v1.x]:").has_value());
    EXPECT_EQ(u.user(), "u");
    EXPECT_FALSE(u.has_password());
    EXPECT_EQ(u.host_kind(), host_kind::ipvfuture);
    EXPECT_TRUE(u.has_port());
    EXPECT_EQ(u.port(), "");
    // The text of the authority is taken as it is, from the input.
    const std::string input = "U:P@H:9";
    ASSERT_TRUE(u.set_authority(input).has_value());
    EXPECT_EQ(u.text(), "http://U:P@H:9/");

    EXPECT_EQ(failure("http:/p", set("h/x")), error::invalid_character);
    EXPECT_EQ(failure("http:/p", set("[::1")), error::invalid_ip_literal);
    EXPECT_EQ(failure("http:/p", set("h:8a")), error::invalid_port);

    EXPECT_EQ(after("http://h//x", [](uri& v) -> void { v.remove_authority(); }), "http:/.//x");
    EXPECT_EQ(after("//u:p@h:1", [](uri& v) -> void { v.remove_authority(); }), "");
    EXPECT_EQ(after("a", [](uri& v) -> void { v.remove_authority(); }), "a");
}

TEST(uri, userinfo) {
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_userinfo("u:p:q"); }), "http://u:p:q@h/");
    uri u = tight("http://h/");
    ASSERT_TRUE(u.set_userinfo("u:p:q").has_value());
    EXPECT_EQ(u.user(), "u");
    EXPECT_EQ(u.password(), "p:q");
    ASSERT_TRUE(u.set_userinfo("v").has_value());
    EXPECT_FALSE(u.has_password());
    ASSERT_TRUE(u.set_userinfo("w:").has_value());
    EXPECT_TRUE(u.has_password());
    EXPECT_EQ(u.password(), "");
    EXPECT_EQ(
        failure("http://h/", [](uri& v) -> result<void> { return v.set_userinfo("u@"); }), error::invalid_character);
    EXPECT_EQ(after("http://h/", [](uri& v) -> result<void> { return v.set_decoded_userinfo("a b:c@d"); }),
        "http://a%20b:c%40d@h/");
    EXPECT_EQ(after("p", [](uri& v) -> result<void> { return v.set_userinfo("u"); }), "//u@/p");
    EXPECT_EQ(after("http://u:p@h/", [](uri& v) -> void { v.remove_userinfo(); }), "http://h/");
}

TEST(uri, user) {
    EXPECT_EQ(after("http://u:p@h/", [](uri& u) -> result<void> { return u.set_user("x"); }), "http://x:p@h/");
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_user(""); }), "http://@h/");
    EXPECT_EQ(failure("http://h/", [](uri& u) -> result<void> { return u.set_user("a:b"); }), error::invalid_character);
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_decoded_user("a:b"); }), "http://a%3Ab@h/");
}

TEST(uri, password) {
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_password("pw"); }), "http://:pw@h/");
    EXPECT_EQ(after("http://u@h/", [](uri& u) -> result<void> { return u.set_password("a:b"); }), "http://u:a:b@h/");
    EXPECT_EQ(after("p", [](uri& u) -> result<void> { return u.set_password("pw"); }), "//:pw@/p");
    EXPECT_EQ(
        failure("http://h/", [](uri& u) -> result<void> { return u.set_password("a@b"); }), error::invalid_character);
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_decoded_password("a@b:c"); }),
        "http://:a%40b:c@h/");
    EXPECT_EQ(after("http://u:p@h/", [](uri& u) -> void { u.remove_password(); }), "http://u@h/");
    EXPECT_EQ(after("http://u@h/", [](uri& u) -> void { u.remove_password(); }), "http://u@h/");
}

TEST(uri, host) {
    const auto set = [](std::string_view host) -> auto {
        return [host](uri& u) -> result<void> { return u.set_host(host); };
    };
    EXPECT_EQ(after("http://h:1/p", set("example.com")), "http://example.com:1/p");
    EXPECT_EQ(after("/p", set("h")), "//h/p");
    EXPECT_EQ(after("http://h/", set("")), "http:///");
    EXPECT_EQ(failure("http://h/", set("a b")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set("a:1")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set("[x]")), error::invalid_ip_literal);
    EXPECT_EQ(failure("http://h/", set("[::1]x")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set("%2")), error::invalid_percent_encoding);
    // An original form may encode what a decoded host name refuses.
    uri u = tight("http://h/");
    ASSERT_TRUE(u.set_host("a%2Fb").has_value());
    EXPECT_EQ(error_of(u.decoded_host()), error::delimiter_in_decoded_host);
}

TEST(uri, host_kind_follows_the_text) {
    uri u = tight("http://h/");
    ASSERT_TRUE(u.set_host("1.2.3.4").has_value());
    EXPECT_EQ(u.host_kind(), host_kind::ipv4);
    ASSERT_TRUE(u.set_host("[::1]").has_value());
    EXPECT_EQ(u.host_kind(), host_kind::ipv6);
    ASSERT_TRUE(u.set_host("1.2.3.256").has_value());
    EXPECT_EQ(u.host_kind(), host_kind::name);
}

TEST(uri, decoded_host_is_read_back) {
    const auto set = [](std::string_view host) -> auto {
        return [host](uri& u) -> result<void> { return u.set_decoded_host(host); };
    };
    EXPECT_EQ(after("http://h/", set("\xC3\xA9t\xC3\xA9.example")), "http://%C3%A9t%C3%A9.example/");
    EXPECT_EQ(after("http://h/", set("a\"b")), "http://a%22b/");
    for (const char c : uripp_test::forbidden_in_decoded_host()) {
        EXPECT_EQ(failure("http://h/", set(std::string(1, c))), error::delimiter_in_decoded_host)
            << static_cast<int>(c);
    }
    uri u = tight("http://h/");
    ASSERT_TRUE(u.set_decoded_host("1.2.3.4").has_value());
    EXPECT_EQ(u.host_kind(), host_kind::ipv4);
    for (const std::string_view host : {"\xC3\xA9t\xC3\xA9", "a\"b<c>", "x+y", "", "\xFF"}) {
        ASSERT_TRUE(u.set_decoded_host(host).has_value());
        EXPECT_EQ(u.decoded_host(), result<std::string>{std::string{host}});
    }
}

TEST(uri, host_ip_addresses) {
    uri u = tight("http://h:8/p");
    ASSERT_TRUE(u.set_host_ipv4(uripp::ipv4_address{0xC0000201U}).has_value());
    EXPECT_EQ(u.text(), "http://192.0.2.1:8/p");
    EXPECT_EQ(u.host_kind(), host_kind::ipv4);
    ASSERT_TRUE(u.set_host_ipv6(uripp_test::from_groups({0x2001, 0xDB8, 0, 0, 0, 0, 0, 1})).has_value());
    EXPECT_EQ(u.text(), "http://[2001:db8::1]:8/p");
    EXPECT_EQ(u.host_kind(), host_kind::ipv6);
    ASSERT_TRUE(u.set_host_ipv6(uripp_test::from_groups({0, 0, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF})).has_value());
    EXPECT_EQ(u.host(), "[::ffff:255.255.255.255]");
    ASSERT_TRUE(
        u.set_host_ipv6(uripp_test::from_groups({0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x7777, 0x8888}))
            .has_value());
    EXPECT_EQ(u.host(), "[1111:2222:3333:4444:5555:6666:7777:8888]");
    EXPECT_TRUE(consistent(u));
    EXPECT_EQ(after("p", [](uri& v) -> result<void> { return v.set_host_ipv4(uripp::ipv4_address{}); }), "//0.0.0.0/p");
}

TEST(uri, port) {
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_port("8080"); }), "http://h:8080/");
    EXPECT_EQ(after("http://h:1/", [](uri& u) -> result<void> { return u.set_port(""); }), "http://h:/");
    EXPECT_EQ(
        after("http://h/", [](uri& u) -> result<void> { return u.set_port("000099999"); }), "http://h:000099999/");
    EXPECT_EQ(failure("http://h/", [](uri& u) -> result<void> { return u.set_port("8a"); }), error::invalid_port);
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_port_number(0); }), "http://h:0/");
    EXPECT_EQ(after("http://h:1/", [](uri& u) -> result<void> { return u.set_port_number(65535); }), "http://h:65535/");
    EXPECT_EQ(after("p", [](uri& u) -> result<void> { return u.set_port_number(80); }), "//:80/p");
    EXPECT_EQ(after("http://h:1/", [](uri& u) -> void { u.remove_port(); }), "http://h/");
    EXPECT_EQ(after("http://h:/", [](uri& u) -> void { u.remove_port(); }), "http://h/");
}

TEST(uri, path_gets_the_prefix_it_needs) {
    const auto set = [](std::string_view path) -> auto {
        return [path](uri& u) -> result<void> { return u.set_path(path); };
    };
    EXPECT_EQ(after("http://h", set("a/b")), "http://h/a/b");
    EXPECT_EQ(after("http://h/x", set("")), "http://h");
    EXPECT_EQ(after("http://h", set("//a")), "http://h//a");
    EXPECT_EQ(after("http:", set("//a")), "http:/.//a");
    EXPECT_EQ(after("", set("//a")), "/.//a");
    EXPECT_EQ(after("", set("a:b")), "./a:b");
    EXPECT_EQ(after("", set("a/b:c")), "a/b:c");
    EXPECT_EQ(after("s:", set("a:b")), "s:a:b");
    EXPECT_EQ(after("?q#f", set("a:b")), "./a:b?q#f");
    uri u = tight("");
    ASSERT_TRUE(u.set_path("a:b").has_value());
    EXPECT_EQ(u.path(), "./a:b");
}

TEST(uri, set_path_validates) {
    const auto set = [](std::string_view path) -> auto {
        return [path](uri& u) -> result<void> { return u.set_path(path); };
    };
    EXPECT_EQ(failure("x", set("a b")), error::invalid_character);
    EXPECT_EQ(failure("x", set("a?b")), error::invalid_character);
    EXPECT_EQ(failure("x", set("a#b")), error::invalid_character);
    EXPECT_EQ(failure("x", set("%4")), error::invalid_percent_encoding);
}

TEST(uri, set_decoded_path_encodes) {
    const auto set_decoded = [](std::string_view path) -> auto {
        return [path](uri& u) -> result<void> { return u.set_decoded_path(path); };
    };
    EXPECT_EQ(after("http://h", set_decoded("a b/c?d#%")), "http://h/a%20b/c%3Fd%23%25");
    EXPECT_EQ(after("", set_decoded("a:b")), "./a:b");
    EXPECT_EQ(after("", set_decoded("//")), "/.//");
}

TEST(uri, set_path_absolute) {
    const auto make = [](bool absolute) -> auto {
        return [absolute](uri& u) -> result<bool> { return u.set_path_absolute(absolute); };
    };
    EXPECT_EQ(after("a/b", make(true)), "/a/b");
    EXPECT_EQ(after("", make(true)), "/");
    EXPECT_EQ(after("http://h", make(true)), "http://h/");
    EXPECT_EQ(after("/a", make(false)), "a");
    EXPECT_EQ(after("/a:b", make(false)), "./a:b");
    EXPECT_EQ(after("s:/a:b", make(false)), "s:a:b");
    EXPECT_EQ(after("http://h/", make(false)), "http://h");
    EXPECT_EQ(after("/.//a", make(false)), ".//a");
    EXPECT_EQ(after("/a", make(true)), "/a");
    EXPECT_EQ(after("a", make(false)), "a");

    uri u = tight("http://h/a");
    EXPECT_EQ(u.set_path_absolute(false), result<bool>{false});
    EXPECT_EQ(u.text(), "http://h/a");
    EXPECT_EQ(u.set_path_absolute(true), result<bool>{true});
    u = tight("x");
    EXPECT_EQ(u.set_path_absolute(true), result<bool>{true});
    EXPECT_EQ(u.text(), "/x");
}

TEST(uri, query_and_fragment) {
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_query(""); }), "http://h/?");
    EXPECT_EQ(
        after("http://h/?a#f", [](uri& u) -> result<void> { return u.set_query("b=1&c=/?"); }), "http://h/?b=1&c=/?#f");
    EXPECT_EQ(failure("http://h/", [](uri& u) -> result<void> { return u.set_query("a#"); }), error::invalid_character);
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_decoded_query("a b#c&d=e"); }),
        "http://h/?a%20b%23c&d=e");
    EXPECT_EQ(after("http://h/?q#f", [](uri& u) -> void { u.remove_query(); }), "http://h/#f");
    EXPECT_EQ(after("http://h/?", [](uri& u) -> void { u.remove_query(); }), "http://h/");

    EXPECT_EQ(after("http://h/?q", [](uri& u) -> result<void> { return u.set_fragment(""); }), "http://h/?q#");
    EXPECT_EQ(after("http://h/#x", [](uri& u) -> result<void> { return u.set_fragment("a/b?c"); }), "http://h/#a/b?c");
    EXPECT_EQ(
        failure("http://h/", [](uri& u) -> result<void> { return u.set_fragment("#"); }), error::invalid_character);
    EXPECT_EQ(after("http://h/", [](uri& u) -> result<void> { return u.set_decoded_fragment("a b#"); }),
        "http://h/#a%20b%23");
    EXPECT_EQ(after("http://h/#f", [](uri& u) -> void { u.remove_fragment(); }), "http://h/");
}

TEST(uri, components_left_alone_keep_their_text) {
    EXPECT_EQ(after("HTTP://U@Ex.COM:080/%7e/./x?Q=%41#F", [](uri& u) -> result<void> { return u.set_port("81"); }),
        "HTTP://U@Ex.COM:81/%7e/./x?Q=%41#F");
    EXPECT_EQ(after("HTTP://U@Ex.COM:080/%7e/./x?Q=%41#F", [](uri& u) -> void { u.remove_query(); }),
        "HTTP://U@Ex.COM:080/%7e/./x#F");
}

TEST(uri, input_may_refer_to_the_value_itself) {
    EXPECT_EQ(
        after("http://h/p?x/y#f", [](uri& u) -> result<void> { return u.set_path(u.query()); }), "http://h/x/y?x/y#f");
    EXPECT_EQ(after("http://h/p?q#frag", [](uri& u) -> result<void> { return u.set_query(u.fragment()); }),
        "http://h/p?frag#frag");
    EXPECT_EQ(after("http://h/p?q", [](uri& u) -> result<void> { return u.set_fragment(u.text()); }),
        "http://h/p?q#http://h/p?q");
    EXPECT_EQ(after("http://h/a%20b", [](uri& u) -> result<void> { return u.set_decoded_query(u.path()); }),
        "http://h/a%20b?/a%2520b");
    EXPECT_EQ(
        after("s://u:p@h:1/x", [](uri& u) -> result<void> { return u.set_authority(u.authority()); }), "s://u:p@h:1/x");
    EXPECT_EQ(
        after("s://h/abc", [](uri& u) -> result<void> { return u.set_scheme(u.path().substr(1)); }), "abc://h/abc");
}

TEST(uri, a_change_that_fits_the_capacity_does_not_allocate) {
    uri u = spare("https://example.com/a/b/c?x=1#fragment");
    const allocations_since counter;
    ASSERT_TRUE(u.set_query("x=1&y=2").has_value());
    ASSERT_TRUE(u.set_host("example.org").has_value());
    ASSERT_TRUE(u.set_decoded_path("a b").has_value());
    ASSERT_TRUE(u.set_scheme("http").has_value());
    ASSERT_TRUE(u.set_port_number(8080).has_value());
    ASSERT_TRUE(u.set_host_ipv6(uripp::ipv6_address{}).has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "http://[::]:8080/a%20b?x=1&y=2#fragment");
}

TEST(uri, removals_never_allocate) {
    uri u = tight("https://user:password@example.com:443/a/b/c?x=1#fragment");
    const allocations_since counter;
    u.remove_password();
    u.remove_port();
    u.remove_fragment();
    u.remove_query();
    u.remove_userinfo();
    u.remove_authority();
    u.remove_scheme();
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "/a/b/c");
}

TEST(uri, a_change_beyond_the_capacity_allocates_once_and_grows_by_half) {
    uri u = tight("https://example.com/a/b/c?x=1#fragment");
    const allocations_since counter;
    ASSERT_TRUE(u.set_query("x=1&y=2&z=3&w=4").has_value());
    EXPECT_EQ(counter.large(), 1U);
    EXPECT_EQ(u.text(), "https://example.com/a/b/c?x=1&y=2&z=3&w=4#fragment");
    // Growing by half left room for a change of the same size.
    const allocations_since next;
    ASSERT_TRUE(u.set_fragment("fragment0123456").has_value());
    EXPECT_EQ(next.all(), 0U);
}

TEST(uri, input_that_refers_to_the_value_out_of_order_allocates_once) {
    uri u = spare("https://example.com/p?segment/of/a/path");
    const allocations_since counter;
    ASSERT_TRUE(u.set_path(u.query()).has_value());
    EXPECT_EQ(counter.large(), 1U);
    EXPECT_EQ(u.text(), "https://example.com/segment/of/a/path?segment/of/a/path");
}

TEST(uri, growing_step_by_step_allocates_a_logarithmic_number_of_times) {
    uri u = tight("https://example.com/start-of-a-long-path");
    std::string path{u.path()};
    const allocations_since counter;
    for (int i = 0; i < 1000; ++i) {
        path += "/segment";
        ASSERT_TRUE(u.set_path(path).has_value());
    }
    // From about 40 to about 8 000 bytes, growing by half each time: about 13 allocations, and the copy of `path`
    // grows too.
    EXPECT_LE(counter.large(), 40U);
    EXPECT_TRUE(consistent(u));
}

auto set_address(std::string_view address) -> auto {
    return [address](uri& u) -> result<void> { return u.set_host_address(address); };
}

auto set_decoded_address(std::string_view address) -> auto {
    return [address](uri& u) -> result<void> { return u.set_decoded_host_address(address); };
}

auto set_ipvfuture(std::string_view address) -> auto {
    return [address](uri& u) -> result<void> { return u.set_host_ipvfuture(address); };
}

/// The kind of host that `change` leaves on the value of `text`.
template <class Change> auto kind_after(std::string_view text, const Change& change) -> host_kind {
    uri u = tight(text);
    EXPECT_TRUE(change(u).has_value()) << text;
    return u.host_kind();
}

TEST(uri, examples_of_setting_the_host_by_address_text) {
    EXPECT_EQ(after("http://h/a", set_address("2001:DB8::1")), "http://[2001:DB8::1]/a");
    EXPECT_EQ(kind_after("http://h/a", set_address("2001:DB8::1")), host_kind::ipv6);
    EXPECT_EQ(after("http://h/a", set_address("192.0.2.1")), "http://192.0.2.1/a");
    EXPECT_EQ(kind_after("http://h/a", set_address("192.0.2.1")), host_kind::ipv4);
    EXPECT_EQ(after("http://h/a", set_address("va.gov")), "http://va.gov/a");
    EXPECT_EQ(kind_after("http://h/a", set_address("va.gov")), host_kind::name);
    EXPECT_EQ(after("http://h/a",
                  set_decoded_address("b\xC3\xBC"
                                      "cher.example")),
        "http://b%C3%BCcher.example/a");
    EXPECT_EQ(failure("http://h/a", set_address("[::1]")), error::invalid_character);
    EXPECT_EQ(failure("http://h/a", set_decoded_address("fe80::1%eth0")), error::delimiter_in_decoded_host);
    EXPECT_EQ(after("http://h/a", set_ipvfuture("v1.x")), "http://[v1.x]/a");
    EXPECT_EQ(kind_after("http://h/a", set_ipvfuture("v1.x")), host_kind::ipvfuture);
    EXPECT_EQ(failure("http://h/a", set_ipvfuture("1.x")), error::invalid_ip_literal);
}

TEST(uri, address_text_that_matches_ipvfuture_stays_a_host_name) {
    for (const std::string_view name : {"va.gov", "vc.ru", "v2.example.com", "v1.x", "V1.x"}) {
        EXPECT_EQ(after("http://h/a", set_address(name)), "http://" + std::string{name} + "/a");
        EXPECT_EQ(kind_after("http://h/a", set_address(name)), host_kind::name) << name;
        EXPECT_EQ(after("http://h/a", set_decoded_address(name)), "http://" + std::string{name} + "/a");
        EXPECT_EQ(kind_after("http://h/a", set_decoded_address(name)), host_kind::name) << name;
    }
}

TEST(uri, address_text_is_ipv6_ipv4_or_a_host_name) {
    const auto check = [](const auto& set) -> void {
        EXPECT_EQ(after("p", set("::1")), "//[::1]/p");
        EXPECT_EQ(after("http://u@h:8/", set("::ffff:192.0.2.1")), "http://u@[::ffff:192.0.2.1]:8/");
        EXPECT_EQ(after("http://h/", set("")), "http:///");
        EXPECT_EQ(after("http://h/", set("1.2.3.04")), "http://1.2.3.04/");
        EXPECT_EQ(kind_after("http://h/", set("1.2.3.04")), host_kind::name);
        EXPECT_EQ(kind_after("http://h/", set("0.0.0.0")), host_kind::ipv4);
    };
    check(set_address);
    check(set_decoded_address);
    // The IPv6 text keeps its case and form, and reads back without the brackets.
    uri u = tight("http://h/");
    ASSERT_TRUE(u.set_host_address("0:0::A").has_value());
    EXPECT_EQ(u.host(), "[0:0::A]");
    EXPECT_EQ(u.host_address(), "0:0::A");
    EXPECT_EQ(u.host_ipv6(), uripp::parse_ipv6_address("::a"));
}

TEST(uri, a_host_name_set_by_address_text_is_validated_or_encoded) {
    EXPECT_EQ(failure("http://h/", set_address("fe80::1%25eth0")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set_address("1.2.3.4:80")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set_address("[v1.x]")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set_address("a b")), error::invalid_character);
    EXPECT_EQ(failure("http://h/", set_address("a%zz")), error::invalid_percent_encoding);
    EXPECT_EQ(after("http://h/", set_address("a%2Fb")), "http://a%2Fb/");
    EXPECT_EQ(after("http://h/", set_address("a!$&'()*+,;=-._~")), "http://a!$&'()*+,;=-._~/");
    EXPECT_EQ(after("http://h/", set_decoded_address("a\"b")), "http://a%22b/");
    for (const char c : uripp_test::forbidden_in_decoded_host()) {
        EXPECT_EQ(failure("http://h/", set_decoded_address(std::string(1, c))), error::delimiter_in_decoded_host)
            << static_cast<int>(c);
    }
}

TEST(uri, ipvfuture_text_is_validated) {
    EXPECT_EQ(after("http://h:1/a", set_ipvfuture("V7.a:b!")), "http://[V7.a:b!]:1/a");
    EXPECT_EQ(after("a", set_ipvfuture("vF.x")), "//[vF.x]/a");
    for (const std::string_view invalid : {"", "v", "v1", "v1.", "vx.a", "v1.a b", "v1.a/", "[v1.x]", "::1"}) {
        EXPECT_EQ(failure("http://h/", set_ipvfuture(invalid)), error::invalid_ip_literal) << invalid;
    }
}

TEST(uri, the_host_address_may_refer_to_the_value_itself) {
    EXPECT_EQ(after("http://[::1]/::2", [](uri& u) -> result<void> { return u.set_host_address(u.path().substr(1)); }),
        "http://[::2]/::2");
    EXPECT_EQ(after("http://[v1.x]/", [](uri& u) -> result<void> { return u.set_host_ipvfuture(u.host_address()); }),
        "http://[v1.x]/");
    EXPECT_EQ(after("http://h/?1.2.3.4", [](uri& u) -> result<void> { return u.set_decoded_host_address(u.query()); }),
        "http://1.2.3.4/?1.2.3.4");
}

TEST(uri, examples_of_removing_the_origin) {
    const auto remove = [](uri& u) -> void { u.remove_origin(); };
    EXPECT_EQ(after("http://h/a?q", remove), "/a?q");
    EXPECT_EQ(after("http://h//a#f", remove), "/.//a#f");
    EXPECT_EQ(after("http:a:b", remove), "./a:b");
    EXPECT_EQ(after("//h", remove), "");
    EXPECT_EQ(after("https://u:p@example.com:443/a/b?x=1#top", remove), "/a/b?x=1#top");
    EXPECT_EQ(after("s:", remove), "");
    EXPECT_EQ(after("s:?q#f", remove), "?q#f");
    EXPECT_EQ(after("//h/a:b", remove), "/a:b");
    EXPECT_EQ(after("s:/.//a", remove), "/.//a");
    EXPECT_EQ(after("a/b?q", remove), "a/b?q");
    EXPECT_EQ(after("", remove), "");
}

TEST(uri, removing_the_origin_never_allocates) {
    uri u = tight("https://user@example.com:8443//a/b:c?x=1#fragment");
    const allocations_since counter;
    u.remove_origin();
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "/.//a/b:c?x=1#fragment");
    EXPECT_TRUE(consistent(u));
}

TEST(uri, reserve_allocates_once_and_keeps_the_text) {
    uri u = tight("http://h/a?q");
    const uripp::detail::offset_table before = uripp::detail::access::offsets_of(u);
    const allocations_since counter;
    ASSERT_TRUE(u.reserve(1000).has_value());
    EXPECT_EQ(counter.large(), 1U);
    EXPECT_GE(u.capacity(), 1000U);
    EXPECT_EQ(u.text(), "http://h/a?q");
    EXPECT_EQ(uripp::detail::access::offsets_of(u), before);
    // The changes that fit the capacity reserved allocate nothing.
    const std::string path = "/" + std::string(500, 'p');
    const allocations_since changes;
    ASSERT_TRUE(u.set_path(path).has_value());
    ASSERT_TRUE(u.segments().push_back("x").has_value());
    ASSERT_TRUE(u.params().append("k", "v").has_value());
    EXPECT_EQ(changes.all(), 0U);
}

TEST(uri, reserve_within_the_capacity_does_nothing) {
    uri u = spare("http://h/a");
    const std::size_t capacity = u.capacity();
    const char* const data = u.c_str();
    const allocations_since counter;
    ASSERT_TRUE(u.reserve(0).has_value());
    ASSERT_TRUE(u.reserve(capacity).has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.capacity(), capacity);
    EXPECT_EQ(u.c_str(), data);
}

TEST(uri, reserve_beyond_max_length_fails_without_allocating) {
    uri u = tight("http://h/a");
    const std::size_t capacity = u.capacity();
    const allocations_since counter;
    EXPECT_EQ(error_of(u.reserve(uripp::max_length + 1)), error::result_too_long);
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.capacity(), capacity);
    EXPECT_EQ(u.text(), "http://h/a");
    EXPECT_TRUE(consistent(u));
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
TEST(uri, a_change_whose_allocation_fails_throws_and_leaves_the_value_unchanged) {
    uri u = tight("https://example.com/a?q#f");
    const uri before = u;
    uripp_test::fail_next_large_allocation();
    EXPECT_THROW(
        { [[maybe_unused]] const result<void> r = u.set_path("/a-path-longer-than-the-capacity"); }, std::bad_alloc);
    EXPECT_EQ(u.text(), before.text());
    EXPECT_EQ(uripp::detail::access::offsets_of(u), uripp::detail::access::offsets_of(before));
    uripp_test::fail_next_large_allocation();
    EXPECT_THROW({ [[maybe_unused]] const result<void> r = u.reserve(1000); }, std::bad_alloc);
    EXPECT_EQ(u.text(), before.text());
    EXPECT_EQ(uripp::detail::access::offsets_of(u), uripp::detail::access::offsets_of(before));
}
#endif

TEST(uri, capacity_covers_the_text) {
    EXPECT_EQ(uri{}.capacity(), std::string{}.capacity());
    for (const std::string_view text : {"", "a", "http://example.com/a/long/enough/path?with=a&query#and-fragment"}) {
        EXPECT_GE(tight(text).capacity(), text.size());
        EXPECT_GE(spare(text).capacity(), text.size() + 64);
    }
}

TEST(uri, clear_keeps_the_capacity) {
    uri u = spare("https://u@example.com:1/a/b?q#f");
    const std::size_t capacity = u.capacity();
    const allocations_since counter;
    u.clear();
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u, uri{});
    EXPECT_EQ(u.text(), "");
    EXPECT_STREQ(u.c_str(), "");
    EXPECT_FALSE(u.has_authority());
    EXPECT_EQ(u.capacity(), capacity);
    EXPECT_TRUE(consistent(u));
    // It is the empty reference: a change starts from nothing.
    ASSERT_TRUE(u.set_host("h").has_value());
    EXPECT_EQ(u.text(), "//h");
}

TEST(uri, swap_exchanges_texts_and_components) {
    uri a = tight("http://a.example/one?x#f");
    uri b = spare("b");
    const std::size_t capacity_a = a.capacity();
    const std::size_t capacity_b = b.capacity();
    const allocations_since counter;
    a.swap(b);
    EXPECT_EQ(a.text(), "b");
    EXPECT_EQ(b.text(), "http://a.example/one?x#f");
    EXPECT_EQ(b.host(), "a.example");
    EXPECT_FALSE(a.has_authority());
    EXPECT_EQ(a.capacity(), capacity_b);
    EXPECT_EQ(b.capacity(), capacity_a);
    EXPECT_TRUE(consistent(a));
    EXPECT_TRUE(consistent(b));

    using std::swap;
    swap(a, b);
    EXPECT_EQ(a.text(), "http://a.example/one?x#f");
    std::ranges::swap(a, b);
    EXPECT_EQ(a.text(), "b");
    EXPECT_EQ(counter.all(), 0U);

    // A proxy keeps its value, and reads what that value holds now.
    const uripp::segments_ref segments = b.segments();
    a.swap(b);
    EXPECT_EQ(segments.front(), "b");
    EXPECT_EQ(b.text(), "b");
}

TEST(uri, swap_with_itself_changes_nothing) {
    uri u = tight("http://h/a?q");
    u.swap(u);
    EXPECT_EQ(u.text(), "http://h/a?q");
    EXPECT_TRUE(consistent(u));
}

TEST(uri, c_str_ends_the_text_with_a_nul) {
    for (const std::string_view text : {"", "a", "http://h/p?q#f"}) {
        const uri u = tight(text);
        EXPECT_EQ(u.c_str(), u.text().data());
        EXPECT_EQ(std::strlen(u.c_str()), text.size());
        EXPECT_EQ(u.c_str()[text.size()], '\0');
    }
}

/// The value that from_origin_form gives for `target`, which must be an origin-form.
auto from_origin_form(std::string_view target) -> result<uri> {
    const result<uripp::origin_form_view> view = uripp::parse_origin_form(target);
    EXPECT_TRUE(view.has_value()) << target;
    return uri::from_origin_form(view.value_or(uripp::origin_form_view{}));
}

TEST(uri, examples_from_an_origin_form) {
    EXPECT_EQ(from_origin_form("/a/b?x=1")->text(), "/a/b?x=1");
    EXPECT_EQ(from_origin_form("/a?")->text(), "/a?");
    EXPECT_TRUE(from_origin_form("/a?")->has_query());
    EXPECT_FALSE(from_origin_form("/a")->has_query());
    EXPECT_EQ(from_origin_form("/")->text(), "/");

    const result<uri> evil = from_origin_form("//evil.com/x?q");
    ASSERT_TRUE(evil.has_value());
    EXPECT_EQ(evil->text(), "/.//evil.com/x?q");
    EXPECT_EQ(evil->path(), "/.//evil.com/x");
    EXPECT_FALSE(evil->has_authority());
    EXPECT_EQ(evil->host_kind(), host_kind::none);
    const uripp::segments_view segments = evil->segments();
    EXPECT_EQ(std::vector<std::string_view>(segments.begin(), segments.end()),
        (std::vector<std::string_view>{".", "", "evil.com", "x"}));
    EXPECT_EQ(evil->query(), "q");
    EXPECT_TRUE(consistent(*evil));

    const result<uri> empty = uri::from_origin_form(uripp::origin_form_view{});
    ASSERT_TRUE(empty.has_value());
    EXPECT_EQ(*empty, uri{});
}

TEST(uri, from_an_origin_form_allocates_once_and_needs_only_the_call) {
    std::string target = "/a/long/enough/path/to/need/the/heap?with=a&query";
    const result<uripp::origin_form_view> view = uripp::parse_origin_form(target);
    ASSERT_TRUE(view.has_value());
    const allocations_since counter;
    const result<uri> u = uri::from_origin_form(*view);
    EXPECT_EQ(counter.large(), 1U);
    target.assign(target.size(), 'x');
    ASSERT_TRUE(u.has_value());
    EXPECT_EQ(u->text(), "/a/long/enough/path/to/need/the/heap?with=a&query");
}

TEST(uri, a_value_from_an_origin_form_has_its_path_and_query) {
    std::size_t prefixed = 0;
    for (const std::string& s : uripp_test::path_and_query_texts()) {
        for (const std::string& text : {s, "/" + s}) {
            const result<uripp::origin_form_view> view = uripp::parse_origin_form(text);
            if (!view) {
                continue;
            }
            const result<uri> u = uri::from_origin_form(*view);
            ASSERT_TRUE(u.has_value()) << text;
            EXPECT_TRUE(consistent(*u)) << text;
            EXPECT_FALSE(u->has_scheme()) << text;
            EXPECT_FALSE(u->has_authority()) << text;
            EXPECT_FALSE(u->has_fragment()) << text;
            // Without the "/." in front of a path that starts with "//", the path and the query are those of the view.
            const bool needs_prefix = view->path().starts_with("//");
            prefixed += needs_prefix ? 1 : 0;
            EXPECT_EQ(u->text(), (needs_prefix ? "/." : "") + text) << text;
            EXPECT_EQ(u->path(), (needs_prefix ? "/." : "") + std::string{view->path()}) << text;
            EXPECT_EQ(u->has_query(), view->has_query()) << text;
            EXPECT_EQ(u->query(), view->query()) << text;
        }
    }
    EXPECT_GT(prefixed, 0U);
}

TEST(uri, random_sequences_of_changes_set_what_they_set_and_keep_the_rest) {
    const std::array<std::string_view, 10> starts{
        "", "http://u:p@h:80/a/b?q#f", "//h", "a:b", "/a", "s:/.//x", "./a:b", "?q", "#f", "http://[::1]:8/"};
    const std::array<std::string_view, 28> arguments{"", "a", "http", "H-1.x", "h", "1.2.3.4", "01.2.3.4", "::1",
        "[::1]", "v1.x", "[v1.x]", "80", "080", "8a", "a b", "%41", "%", "%zz", "a:b", "u:p@h:1", "/", "//x", "/a/b",
        "a/b", "?#", ".", "..", "\x01\x02\x03\x04"};
    std::mt19937 random{20261213}; // NOLINT(bugprone-random-generator-seed): the same changes on every run
    for (std::size_t run = 0; run < 3000; ++run) {
        std::string input = uripp_test::sized(starts[random() % starts.size()]);
        for (std::size_t change = 0; change < 6; ++change) {
            input += static_cast<char>(random() % uripp_test::modification_count);
            input += uripp_test::sized(arguments[random() % arguments.size()]);
        }
        ASSERT_EQ(uripp_test::modification_mismatch(input), std::nullopt);
    }
}

TEST(uri, a_fuzz_input_of_changes_may_end_inside_a_text) {
    EXPECT_EQ(uripp_test::modification_mismatch(std::string{"\x05"} + "ab"), std::nullopt);
    EXPECT_EQ(uripp_test::modification_mismatch(uripp_test::sized("a:b") + '\x07' + '\x09' + "/x"), std::nullopt);
}

} // namespace
