#include "test_support.hpp"
#include "uripp/authority_view.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <concepts>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

using uripp::authority_view;
using uripp::error;
using uripp::host_kind;
using uripp_test::error_of;
using uripp_test::has_member;
using uripp_test::port_result;
using uripp_test::port_value;

/// The view of text that must parse as an authority; the default view when it does not.
auto authority_of(std::string_view text) -> authority_view {
    const uripp::result<authority_view> view = uripp::parse_authority(text);
    EXPECT_TRUE(view.has_value()) << text << ": " << ::testing::PrintToString(error_of(view));
    return view.value_or(authority_view{});
}

/// The port when there is one, or nothing.
auto port_or_none(const authority_view& view) -> std::optional<std::string_view> {
    return view.has_port() ? std::optional{view.port()} : std::nullopt;
}

/// The userinfo when there is one, or nothing.
auto userinfo_or_none(const authority_view& view) -> std::optional<std::string_view> {
    return view.has_userinfo() ? std::optional{view.userinfo()} : std::nullopt;
}

const port_result no_port_number = std::optional<std::uint16_t>{};

template <class T>
concept streamable = requires(std::ostream& os, const T& value) { os << value; };

TEST(authority_view, is_a_trivially_copyable_value) {
    static_assert(std::is_nothrow_default_constructible_v<authority_view>);
    static_assert(std::is_trivially_copyable_v<authority_view>);
    static_assert(!std::is_constructible_v<authority_view, std::string_view, const uripp::detail::authority_table&>);
    static_assert(!std::is_constructible_v<authority_view, std::string_view>);
    SUCCEED();
}

TEST(authority_view, is_no_uri_view) {
    static_assert(!std::is_convertible_v<authority_view, uripp::uri_view>);
    static_assert(!std::is_constructible_v<uripp::uri_view, authority_view>);
    static_assert(!std::derived_from<authority_view, uripp::uri_base>);
    static_assert(has_member<authority_view>([](const auto& v) -> decltype(v.host()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.has_host()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.has_authority()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.authority()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.scheme()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.has_scheme()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.effective_port()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.path()) {}));
    static_assert(!has_member<authority_view>([](const auto& v) -> decltype(v.reference_kind()) {}));
    SUCCEED();
}

TEST(authority_view, has_no_comparison_hash_or_formatting) {
    static_assert(!std::equality_comparable<authority_view>);
    static_assert(!std::three_way_comparable<authority_view>);
    static_assert(!std::is_default_constructible_v<std::hash<authority_view>>);
    static_assert(!std::formattable<authority_view, char>);
    static_assert(!streamable<authority_view>);
    SUCCEED();
}

TEST(authority_view, default_view_is_the_empty_authority) {
    const authority_view view;
    const authority_view parsed = authority_of("");
    for (const authority_view* v : {&view, &parsed}) {
        EXPECT_EQ(v->text(), "");
        EXPECT_EQ(v->host(), "");
        EXPECT_EQ(v->host_kind(), host_kind::name);
        EXPECT_FALSE(v->has_userinfo());
        EXPECT_FALSE(v->has_port());
        EXPECT_EQ(v->port_number(), no_port_number);
        EXPECT_EQ(v->host_and_port(), "");
    }
}

TEST(authority_view, reads_the_host_and_the_port) {
    struct row {
        std::string_view text;
        std::string_view host;
        host_kind kind;
        std::optional<std::string_view> port;
    };
    const std::array<row, 8> rows{{
        {.text = "example.com:443", .host = "example.com", .kind = host_kind::name, .port = "443"},
        {.text = "127.0.0.1:8080", .host = "127.0.0.1", .kind = host_kind::ipv4, .port = "8080"},
        {.text = "[::1]:443", .host = "[::1]", .kind = host_kind::ipv6, .port = "443"},
        {.text = "localhost", .host = "localhost", .kind = host_kind::name, .port = std::nullopt},
        {.text = "h:", .host = "h", .kind = host_kind::name, .port = ""},
        {.text = "u@h:1", .host = "h", .kind = host_kind::name, .port = "1"},
        {.text = "a,b", .host = "a,b", .kind = host_kind::name, .port = std::nullopt},
        {.text = "[v1.x]:0", .host = "[v1.x]", .kind = host_kind::ipvfuture, .port = "0"},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const authority_view view = authority_of(r.text);
        EXPECT_EQ(view.text(), r.text);
        EXPECT_EQ(view.text().data(), r.text.data());
        EXPECT_EQ(view.host(), r.host);
        EXPECT_EQ(view.host_kind(), r.kind);
        EXPECT_EQ(port_or_none(view), r.port);
    }
}

TEST(authority_view, reads_the_userinfo) {
    const authority_view view = authority_of("u:p@h:80");
    EXPECT_EQ(userinfo_or_none(view), "u:p");
    EXPECT_TRUE(view.has_user());
    EXPECT_EQ(view.user(), "u");
    EXPECT_TRUE(view.has_password());
    EXPECT_EQ(view.password(), "p");
    EXPECT_EQ(view.host(), "h");

    const authority_view without_password = authority_of("u@h");
    EXPECT_EQ(userinfo_or_none(without_password), "u");
    EXPECT_FALSE(without_password.has_password());
    EXPECT_EQ(without_password.password(), "");

    EXPECT_EQ(userinfo_or_none(authority_of("@h")), "");
    EXPECT_TRUE(authority_of("u:@h").has_password());
    EXPECT_EQ(authority_of("u:@h").password(), "");
    EXPECT_EQ(userinfo_or_none(authority_of("h")), std::nullopt);
    EXPECT_FALSE(authority_of("h").has_user());
}

TEST(authority_view, decoded_forms_decode_each_percent_encoding_and_keep_plus) {
    const authority_view view = authority_of("a%40b+c:p%3Aw@h");
    EXPECT_EQ(view.decoded_userinfo(), "a@b+c:p:w");
    EXPECT_EQ(view.decoded_user(), "a@b+c");
    EXPECT_EQ(view.decoded_password(), "p:w");
    EXPECT_EQ(authority_of("h").decoded_userinfo(), "");
}

TEST(authority_view, port_number) {
    EXPECT_EQ(authority_of("example.com:443").port_number(), port_value(443));
    EXPECT_EQ(authority_of("h:0080").port_number(), port_value(80));
    EXPECT_EQ(authority_of("h:0").port_number(), port_value(0));
    EXPECT_EQ(authority_of("h:65535").port_number(), port_value(65535));
    EXPECT_EQ(error_of(authority_of("h:65536").port_number()), error::port_out_of_range);
    EXPECT_EQ(error_of(authority_of("h:" + std::string(1000, '9')).port_number()), error::port_out_of_range);
    EXPECT_EQ(authority_of("h:").port_number(), no_port_number);
    EXPECT_EQ(authority_of("h").port_number(), no_port_number);
}

TEST(authority_view, host_identification) {
    const authority_view ipv4 = authority_of("127.0.0.1:8080");
    EXPECT_EQ(ipv4.host_ipv4(), uripp::ipv4_address::loopback());
    EXPECT_EQ(ipv4.host_ipv6(), std::nullopt);
    EXPECT_EQ(ipv4.host_address(), "127.0.0.1");

    const authority_view ipv6 = authority_of("[::1]:443");
    EXPECT_EQ(ipv6.host_ipv6(), uripp::ipv6_address::loopback());
    EXPECT_EQ(ipv6.host_ipv6().transform(&uripp::ipv6_address::to_string), "::1");
    EXPECT_EQ(ipv6.host_address(), "::1");
    EXPECT_EQ(ipv6.host_address().data(), ipv6.text().data() + 1);
    EXPECT_EQ(ipv6.host_ipv4(), std::nullopt);
    EXPECT_FALSE(ipv6.host_ipvfuture().has_value());

    const authority_view future = authority_of("[v1F.a:b]");
    const std::optional<uripp::ipvfuture> parts = future.host_ipvfuture();
    EXPECT_TRUE(parts.has_value() && parts->version == "1F" && parts->address == "a:b");
    EXPECT_EQ(future.host_address(), "v1F.a:b");

    // Only four decimal numbers make an IPv4 address.
    EXPECT_EQ(authority_of("0x7f.1").host_kind(), host_kind::name);
    EXPECT_EQ(authority_of("0x7f.1").host_ipv4(), std::nullopt);
    EXPECT_EQ(authority_of("0x7f.1").host_address(), "0x7f.1");
}

TEST(authority_view, decoded_host) {
    EXPECT_EQ(authority_of("ex%61mple.com:80").decoded_host(), "example.com");
    EXPECT_EQ(error_of(authority_of("good%2Fevil").decoded_host()), error::delimiter_in_decoded_host);
    EXPECT_EQ(authority_of("good%2Fevil").host(), "good%2Fevil");
    EXPECT_EQ(authority_of("[::1]").decoded_host(), "[::1]");
    EXPECT_EQ(authority_of("192.0.2.1").decoded_host(), "192.0.2.1");
    EXPECT_EQ(authority_of("").decoded_host(), "");
}

TEST(authority_view, host_and_port_runs_from_the_host_to_the_end) {
    constexpr std::string_view text = "u:p@h:80";
    const authority_view view = authority_of(text);
    EXPECT_EQ(view.host_and_port(), "h:80");
    EXPECT_EQ(view.host_and_port().data(), text.data() + 4);
    EXPECT_EQ(authority_of("example.com:443").host_and_port(), "example.com:443");
    EXPECT_EQ(authority_of("[::1]").host_and_port(), "[::1]");
    EXPECT_EQ(authority_of("@h:").host_and_port(), "h:");
    EXPECT_EQ(authority_of("u@").host_and_port(), "");
}

TEST(authority_view, everything_refers_to_the_callers_text) {
    const std::string text = "u@[v1.x]:8";
    std::string_view host;
    std::optional<uripp::ipvfuture> parts;
    {
        const authority_view view = authority_of(text);
        host = view.host();
        parts = view.host_ipvfuture();
    }
    EXPECT_EQ(host.data(), text.data() + 2);
    EXPECT_TRUE(parts.has_value() && parts->address.data() == text.data() + 6);
}

TEST(authority_view, can_be_declared_first_and_assigned_later) {
    authority_view view;
    view = authority_of("h:1");
    EXPECT_EQ(view.port_number(), port_value(1));
    const std::vector<authority_view> views{view, authority_of("g")};
    EXPECT_EQ(views[1].host(), "g");
}

} // namespace
