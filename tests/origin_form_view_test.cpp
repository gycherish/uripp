#include "test_support.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <compare>
#include <concepts>
#include <format>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

using uripp::origin_form_view;
using uripp_test::has_member;

/// The view of text that must parse as an origin-form; the default view when it does not.
auto origin_form_of(std::string_view text) -> origin_form_view {
    const uripp::result<origin_form_view> view = uripp::parse_origin_form(text);
    EXPECT_TRUE(view.has_value()) << text << ": " << ::testing::PrintToString(uripp_test::error_of(view));
    return view.value_or(origin_form_view{});
}

auto segments_of(const origin_form_view& view) -> std::vector<std::string_view> {
    return {view.segments().begin(), view.segments().end()};
}

/// The query when there is one, or nothing.
auto query_or_none(const origin_form_view& view) -> std::optional<std::string_view> {
    return view.has_query() ? std::optional{view.query()} : std::nullopt;
}

template <class T>
concept streamable = requires(std::ostream& os, const T& value) { os << value; };

TEST(origin_form_view, is_a_trivially_copyable_value) {
    static_assert(std::is_nothrow_default_constructible_v<origin_form_view>);
    static_assert(std::is_trivially_copyable_v<origin_form_view>);
    static_assert(
        !std::is_constructible_v<origin_form_view, std::string_view, const uripp::detail::origin_form_table&>);
    static_assert(!std::is_constructible_v<origin_form_view, std::string_view>);
    SUCCEED();
}

TEST(origin_form_view, is_no_uri_view) {
    static_assert(!std::is_convertible_v<origin_form_view, uripp::uri_view>);
    static_assert(!std::is_constructible_v<uripp::uri_view, origin_form_view>);
    static_assert(!std::is_constructible_v<uripp::uri, origin_form_view>);
    static_assert(!std::derived_from<origin_form_view, uripp::uri_base>);
    static_assert(has_member<origin_form_view>([](const auto& v) -> decltype(v.path()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.scheme()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.authority()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.host()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.port()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.fragment()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.has_fragment()) {}));
    static_assert(!has_member<origin_form_view>([](const auto& v) -> decltype(v.reference_kind()) {}));
    SUCCEED();
}

TEST(origin_form_view, has_no_comparison_hash_or_formatting) {
    static_assert(!std::equality_comparable<origin_form_view>);
    static_assert(!std::three_way_comparable<origin_form_view>);
    static_assert(!std::is_default_constructible_v<std::hash<origin_form_view>>);
    static_assert(!std::formattable<origin_form_view, char>);
    static_assert(!streamable<origin_form_view>);
    SUCCEED();
}

TEST(origin_form_view, default_view_is_an_empty_path_without_a_query) {
    const origin_form_view view;
    EXPECT_EQ(view.text(), "");
    EXPECT_EQ(view.path(), "");
    EXPECT_FALSE(view.has_query());
    EXPECT_EQ(view.query(), "");
    EXPECT_TRUE(view.segments().empty());
    EXPECT_TRUE(view.params().empty());
    EXPECT_EQ(view.target(), "");
    EXPECT_EQ(view.resource(), "");
    EXPECT_EQ(view.decoded_path(), "");
}

TEST(origin_form_view, reads_the_path_and_the_query) {
    EXPECT_EQ(origin_form_of("/").path(), "/");
    EXPECT_EQ(query_or_none(origin_form_of("/")), std::nullopt);
    EXPECT_EQ(origin_form_of("/a/b?q=1").path(), "/a/b");
    EXPECT_EQ(query_or_none(origin_form_of("/a/b?q=1")), "q=1");
    EXPECT_EQ(origin_form_of("/a?").path(), "/a");
    EXPECT_EQ(query_or_none(origin_form_of("/a?")), "");
    EXPECT_EQ(origin_form_of("/a?b?c").path(), "/a");
    EXPECT_EQ(query_or_none(origin_form_of("/a?b?c")), "b?c");
}

TEST(origin_form_view, a_path_that_starts_with_two_slashes_is_still_a_path) {
    const origin_form_view view = origin_form_of("//evil.com/x");
    EXPECT_EQ(view.path(), "//evil.com/x");
    EXPECT_FALSE(view.has_query());
    EXPECT_EQ(segments_of(view), (std::vector<std::string_view>{"", "evil.com", "x"}));
    EXPECT_EQ(view.target(), "//evil.com/x");
}

TEST(origin_form_view, everything_refers_to_the_callers_text) {
    const std::string text = "/a/b?k=v";
    std::string_view whole;
    std::string_view path;
    std::string_view query;
    uripp::segments_view segments;
    {
        const origin_form_view view = origin_form_of(text);
        whole = view.text();
        path = view.path();
        query = view.query();
        segments = view.segments();
    }
    EXPECT_EQ(whole.data(), text.data());
    EXPECT_EQ(path.data(), text.data());
    EXPECT_EQ(query.data(), text.data() + 5);
    EXPECT_EQ(segments.back(), "b");
    EXPECT_EQ(segments.back().data(), text.data() + 3);
}

TEST(origin_form_view, decoded_forms_decode_each_percent_encoding_and_keep_plus) {
    const origin_form_view view = origin_form_of("/a%20b/c%2Fd?x=%26&y+z");
    EXPECT_EQ(view.decoded_path(), "/a b/c/d");
    EXPECT_EQ(view.decoded_query(), "x=&&y+z");
    EXPECT_EQ(origin_form_of("/a").decoded_query(), "");
}

TEST(origin_form_view, segments_and_params_read_the_path_and_the_query) {
    const origin_form_view view = origin_form_of("/users/42/a%2Fb?a=1;b=2&a=3");
    EXPECT_EQ(segments_of(view), (std::vector<std::string_view>{"users", "42", "a%2Fb"}));
    EXPECT_TRUE(view.segments().is_absolute());
    EXPECT_EQ(view.params().size(), 2U);
    EXPECT_EQ(view.params().find("a")->value(), "1;b=2");
    EXPECT_EQ(view.params({.semicolon_separator = true}).size(), 3U);
    EXPECT_EQ(view.params({.semicolon_separator = true}).count("a"), 2U);
    EXPECT_EQ(view.params({.semicolon_separator = true}).find_last("a")->value(), "3");
    EXPECT_EQ(origin_form_of("/a?").params().size(), 0U);
}

TEST(origin_form_view, target_and_resource_are_the_whole_text) {
    for (const std::string_view text : {"/", "/a/b?q=1", "/a?", "/a?b?c", "//evil.com/x"}) {
        SCOPED_TRACE(text);
        const origin_form_view view = origin_form_of(text);
        EXPECT_EQ(view.text(), text);
        EXPECT_EQ(view.text().data(), text.data());
        EXPECT_EQ(view.target(), text);
        EXPECT_EQ(view.target().data(), text.data());
        EXPECT_EQ(view.resource(), text);
        EXPECT_EQ(view.resource().data(), text.data());
    }
}

TEST(origin_form_view, can_be_declared_first_and_assigned_later) {
    origin_form_view view;
    EXPECT_EQ(view.path(), "");
    view = origin_form_of("/x?y");
    EXPECT_EQ(view.path(), "/x");
    EXPECT_EQ(view.query(), "y");
    const std::vector<origin_form_view> views{view, origin_form_of("/z")};
    EXPECT_EQ(views[1].path(), "/z");
}

} // namespace
