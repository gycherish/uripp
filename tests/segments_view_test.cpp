#include "uripp/detail/access.hpp"
#include "uripp/segments_view.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::segments_view;

/// The view of the segments of a path the library has validated.
auto path_view(std::string_view path) -> segments_view { return uripp::detail::access::construct<segments_view>(path); }

// Path segments (design section 8)

auto segments_of(std::string_view path) -> std::vector<std::string_view> {
    const segments_view view = path_view(path);
    return {view.begin(), view.end()};
}

TEST(segments_view, segments_view_models_a_borrowed_forward_view) {
    static_assert(std::ranges::forward_range<segments_view>);
    static_assert(std::ranges::borrowed_range<segments_view>);
    static_assert(std::ranges::view<segments_view>);
    static_assert(std::forward_iterator<segments_view::iterator>);
    static_assert(std::same_as<std::ranges::range_reference_t<segments_view>, std::string_view>);
}

TEST(segments_view, segments_table) {
    using segments = std::vector<std::string_view>;
    EXPECT_EQ(segments_of(""), segments{});
    EXPECT_EQ(segments_of("/"), segments{});
    EXPECT_EQ(segments_of("/a/b/"), (segments{"a", "b", ""}));
    EXPECT_EQ(segments_of("a//b"), (segments{"a", "", "b"}));
    EXPECT_EQ(segments_of("//a"), (segments{"", "a"}));
    EXPECT_EQ(segments_of("/.//a"), (segments{".", "", "a"}));
    EXPECT_EQ(segments_of("a"), segments{"a"});
    EXPECT_EQ(segments_of("a/"), (segments{"a", ""}));
    EXPECT_EQ(segments_of("//"), (segments{"", ""}));

    EXPECT_FALSE(path_view("").is_absolute());
    EXPECT_TRUE(path_view("/").is_absolute());
    EXPECT_FALSE(path_view("a//b").is_absolute());
    EXPECT_TRUE(path_view("//a").is_absolute());
}

TEST(segments_view, segments_count_and_index) {
    for (const std::string_view path : {"", "/", "/a/b/", "a//b", "//a", "a", "/a"}) {
        const segments_view view = path_view(path);
        const std::vector<std::string_view> expected = segments_of(path);
        EXPECT_EQ(view.size(), expected.size()) << path;
        EXPECT_EQ(view.empty(), expected.empty()) << path;
        EXPECT_EQ(static_cast<std::size_t>(std::ranges::distance(view)), expected.size()) << path;
        for (std::size_t i = 0; i < expected.size(); ++i) {
            EXPECT_EQ(view[i], expected[i]) << path << " " << i;
        }
    }
    const segments_view empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.begin(), empty.end());
}

TEST(segments_view, segments_point_into_the_path_even_when_empty) {
    constexpr std::string_view path = "/a//bc/";
    const segments_view view = path_view(path);
    std::vector<std::size_t> offsets;
    for (const std::string_view segment : view) {
        offsets.push_back(static_cast<std::size_t>(segment.data() - path.data()));
    }
    EXPECT_EQ(offsets, (std::vector<std::size_t>{1, 3, 4, 7}));
    auto it = view.begin();
    EXPECT_EQ(it->size(), 1U);
    const auto old = it++;
    EXPECT_EQ(*old, "a");
    EXPECT_EQ(it->data(), path.data() + 3);
}

TEST(segments_view, decoded_segments) {
    const segments_view view = path_view("/a%2Fb/%41+/");
    std::vector<std::string> decoded;
    for (std::string segment : view.decoded()) {
        decoded.push_back(std::move(segment));
    }
    EXPECT_EQ(decoded, (std::vector<std::string>{"a/b", "A+", ""}));
    static_assert(std::ranges::forward_range<decltype(view.decoded())>);
}

TEST(segments_view, segment_iterators_outlive_their_view) {
    constexpr std::string_view path = "/x/y";
    segments_view::iterator it;
    {
        const segments_view view = path_view(path);
        it = std::ranges::find(view, "y");
    }
    EXPECT_EQ(*it, "y");
    EXPECT_EQ(it->data(), path.data() + 3);
}

TEST(segments_view, only_the_default_constructor_is_public) {
    static_assert(std::is_nothrow_default_constructible_v<segments_view>);
    static_assert(!std::is_constructible_v<segments_view, std::string_view>);
    static_assert(!std::is_convertible_v<std::string_view, segments_view>);
}

} // namespace
