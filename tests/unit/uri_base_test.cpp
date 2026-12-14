#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <format>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace {

using uripp::host_kind;
using uripp::reference_kind;
using uripp::scheme_table;
using uripp::uri_base;
using uripp::uri_view;
using uripp_test::port_value;
using uripp_test::view_of;

/// A type of a program's own, derived from uri_view in another namespace.
struct tagged_view : uri_view {
    int tag{};
};

TEST(uri_base, it_is_the_public_base_of_uri_view) {
    static_assert(std::derived_from<uri_view, uri_base>);
    static_assert(std::is_convertible_v<const uri_view&, const uri_base&>);
    static_assert(!std::is_polymorphic_v<uri_base>);
    SUCCEED();
}

TEST(uri_base, it_cannot_be_constructed_copied_or_assigned_on_its_own) {
    static_assert(!std::is_default_constructible_v<uri_base>);
    static_assert(!std::is_constructible_v<uri_base, const uripp::detail::offset_table&>);
    static_assert(!std::is_copy_constructible_v<uri_base>);
    static_assert(!std::is_move_constructible_v<uri_base>);
    static_assert(!std::is_copy_assignable_v<uri_base>);
    static_assert(!std::is_move_assignable_v<uri_base>);
    SUCCEED();
}

TEST(uri_base, accessors_work_on_a_type_derived_from_uri_view) {
    const tagged_view derived{view_of("HTTP://u:p%40ss@[::1]:0443/a/b%2F?k=v&w#f"), 7};
    EXPECT_EQ(derived.tag, 7);
    EXPECT_EQ(derived.scheme(), "HTTP");
    EXPECT_EQ(derived.authority(), "u:p%40ss@[::1]:0443");
    EXPECT_EQ(derived.decoded_password(), "p@ss");
    EXPECT_EQ(derived.host_kind(), host_kind::ipv6);
    EXPECT_EQ(derived.host_address(), "::1");
    EXPECT_EQ(derived.host_ipv6().transform(&uripp::ipv6_address::to_string), "::1");
    EXPECT_EQ(derived.port_number(), port_value(443));
    EXPECT_EQ(derived.effective_port(scheme_table{}), port_value(443));
    EXPECT_EQ(derived.reference_kind(), reference_kind::uri);
    EXPECT_EQ(derived.segments().size(), 2U);
    EXPECT_EQ(derived.params().find("k")->value(), "v");
    EXPECT_EQ(derived.display_text(), "HTTP://u@[::1]:0443/a/b%2F?k=v&w#f");
}

TEST(uri_base, the_stream_operator_and_the_formatter_take_any_derived_type) {
    const tagged_view derived{view_of("http://h/p?q"), 1};
    // The stream operator is in namespace uripp; argument-dependent lookup finds it through the base.
    std::ostringstream os;
    os << derived;
    EXPECT_EQ(os.str(), "http://h/p?q");
    static_assert(std::formattable<tagged_view, char>);
    EXPECT_EQ(std::format("{:.4}", derived), "http");
}

TEST(uri_base, the_library_reads_the_offset_table_through_access) {
    constexpr std::string_view text = "http://u:p@h:80/a?q#f";
    const uri_view view = view_of(text);
    EXPECT_EQ(uripp::detail::access::offsets_of(view), *uripp::detail::parse_offsets(text));
    const tagged_view derived{view, 0};
    EXPECT_EQ(uripp::detail::access::offsets_of(derived), *uripp::detail::parse_offsets(text));
}

TEST(uri_base, combinations_are_consecutive_parts_of_the_text) {
    struct row {
        std::string_view text;
        std::string_view target;
        std::string_view host_and_port;
        std::string_view origin;
        std::string_view resource;
    };
    const std::array<row, 8> rows{{
        {.text = "http://u@h:8/p?q#f",
            .target = "/p?q",
            .host_and_port = "h:8",
            .origin = "http://u@h:8",
            .resource = "/p?q#f"},
        {.text = "http://h", .target = "", .host_and_port = "h", .origin = "http://h", .resource = ""},
        {.text = "http://h?q#f", .target = "?q", .host_and_port = "h", .origin = "http://h", .resource = "?q#f"},
        {.text = "http://[::1]:/a",
            .target = "/a",
            .host_and_port = "[::1]:",
            .origin = "http://[::1]:",
            .resource = "/a"},
        {.text = "//h/p", .target = "/p", .host_and_port = "h", .origin = "//h", .resource = "/p"},
        {.text = "file:///x", .target = "/x", .host_and_port = "", .origin = "file://", .resource = "/x"},
        {.text = "mailto:a@b?s#f", .target = "a@b?s", .host_and_port = "", .origin = "", .resource = "a@b?s#f"},
        {.text = "#f", .target = "", .host_and_port = "", .origin = "", .resource = "#f"},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const uri_view view = view_of(r.text);
        EXPECT_EQ(view.target(), r.target);
        EXPECT_EQ(view.host_and_port(), r.host_and_port);
        EXPECT_EQ(view.origin(), r.origin);
        EXPECT_EQ(view.resource(), r.resource);
        // Each starts where its first component does, even when it is empty; the origin at the start of the text.
        EXPECT_EQ(view.target().data(), view.path().data());
        EXPECT_EQ(view.host_and_port().data(), view.host().data());
        EXPECT_EQ(view.origin().data(), r.text.data());
        EXPECT_EQ(view.resource().data(), view.path().data());
    }
    constexpr std::string_view mailto = "mailto:a@b";
    EXPECT_EQ(view_of(mailto).host_and_port().data(), mailto.data() + 7);
}

TEST(uri_base, combinations_work_on_any_derived_type) {
    const tagged_view derived{view_of("https://u:p@h:443/a?b#c"), 2};
    EXPECT_EQ(derived.target(), "/a?b");
    EXPECT_EQ(derived.host_and_port(), "h:443");
    EXPECT_EQ(derived.origin(), "https://u:p@h:443");
    EXPECT_EQ(derived.resource(), "/a?b#c");
    EXPECT_TRUE(derived.has_scheme("HTTPS"));
    const uripp::uri value = uripp_test::tight("https://u:p@h:443/a?b#c");
    EXPECT_EQ(value.target(), "/a?b");
    EXPECT_EQ(value.host_and_port(), "h:443");
    EXPECT_EQ(value.origin(), "https://u:p@h:443");
    EXPECT_EQ(value.resource(), "/a?b#c");
    EXPECT_EQ(value.target().data(), value.text().data() + 17);
    EXPECT_TRUE(value.has_scheme("https"));
}

TEST(uri_base, has_scheme_with_a_name_ignores_ascii_case) {
    EXPECT_TRUE(view_of("HTTPS://h/").has_scheme("https"));
    EXPECT_TRUE(view_of("https://h/").has_scheme("HTTPS"));
    EXPECT_FALSE(view_of("HTTPS://h/").has_scheme("http"));
    EXPECT_FALSE(view_of("http://h/").has_scheme("https"));
    EXPECT_TRUE(view_of("Svn+SSH://h/").has_scheme("svn+ssh"));
    EXPECT_FALSE(view_of("svn+ssh://h/").has_scheme("svn-ssh"));
    EXPECT_FALSE(view_of("a://h/").has_scheme("\xC1"));
}

TEST(uri_base, has_scheme_with_a_name_is_false_without_a_scheme) {
    EXPECT_FALSE(view_of("//h/").has_scheme("http"));
    EXPECT_FALSE(view_of("").has_scheme(""));
    EXPECT_FALSE(view_of("/a:b").has_scheme("a"));
}

TEST(uri_base, has_scheme_with_an_empty_name_is_false) {
    const uri_view view = view_of("http://h/");
    EXPECT_TRUE(view.has_scheme());
    EXPECT_FALSE(view.has_scheme(""));
    EXPECT_FALSE(view.has_scheme("http:"));
}

TEST(uri_base, accessors_on_a_temporary_view_hold_until_the_end_of_the_statement) {
    const std::string text = "http://h/path";
    EXPECT_EQ(std::string{uripp::parse(text)->path()}, "/path");
    EXPECT_EQ(view_of("http://h/a/b").segments().size(), 2U);
}

} // namespace
