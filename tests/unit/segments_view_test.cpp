#include "test_support.hpp"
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

auto segments_of(std::string_view path) -> std::vector<std::string_view> {
    const segments_view view = path_view(path);
    return {view.begin(), view.end()};
}

/// Where each segment is in `path`, as offset and size, so that equal texts at different places differ.
auto positions(std::string_view path, const std::vector<std::string_view>& segments)
    -> std::vector<std::pair<std::size_t, std::size_t>> {
    std::vector<std::pair<std::size_t, std::size_t>> out;
    out.reserve(segments.size());
    for (const std::string_view segment : segments) {
        out.emplace_back(static_cast<std::size_t>(segment.data() - path.data()), segment.size());
    }
    return out;
}

TEST(segments_view, models_a_borrowed_bidirectional_common_view) {
    static_assert(std::ranges::bidirectional_range<segments_view>);
    static_assert(std::ranges::common_range<segments_view>);
    static_assert(std::ranges::borrowed_range<segments_view>);
    static_assert(std::ranges::view<segments_view>);
    static_assert(std::bidirectional_iterator<segments_view::iterator>);
    static_assert(!std::random_access_iterator<segments_view::iterator>);
    static_assert(std::same_as<std::ranges::range_reference_t<segments_view>, std::string_view>);
    static_assert(std::ranges::bidirectional_range<decltype(segments_view{}.decoded())>);
}

TEST(segments_view, backward_iteration_reverses_forward_iteration) {
    std::size_t paths = 0;
    for (const std::string& path : uripp_test::all_texts("a/.", 7)) {
        SCOPED_TRACE(path);
        const segments_view view = path_view(path);
        std::vector<std::string_view> backward = uripp_test::walked_backward(view);
        std::ranges::reverse(backward);
        EXPECT_EQ(positions(path, backward), positions(path, segments_of(path)));
        ++paths;
    }
    EXPECT_EQ(paths, 3280U);
}

TEST(segments_view, backward_iteration_stops_at_the_start_of_the_path) {
    // A path in the middle of a text after a byte other than '/', as the path of "s:a//b" is: the step back from the
    // first segment must stop at the start of the path, as no separator precedes it.
    constexpr std::string_view text = "s:a//b?q";
    const std::string_view path = text.substr(2, 4);
    const segments_view view = path_view(path);
    EXPECT_EQ(positions(text, uripp_test::walked_backward(view)),
        (std::vector<std::pair<std::size_t, std::size_t>>{{5, 1}, {4, 0}, {2, 1}}));
}

TEST(segments_view, decrement_steps_back_one_segment) {
    constexpr std::string_view path = "/a//bc";
    const segments_view view = path_view(path);
    auto it = view.end();
    const auto old = it--;
    EXPECT_EQ(old, view.end());
    EXPECT_EQ(*it, "bc");
    EXPECT_EQ(it->data(), path.data() + 4);
    --it;
    EXPECT_TRUE(it->empty());
    EXPECT_EQ(it->data(), path.data() + 3);
    EXPECT_EQ(*--it, "a");
    EXPECT_EQ(it, view.begin());
    EXPECT_EQ(*std::ranges::prev(view.end(), 2), "");
    EXPECT_EQ(++std::ranges::prev(view.end()), view.end());
}

TEST(segments_view, front_and_back_are_the_first_and_last_segments) {
    const auto ends = [](std::string_view path) -> std::pair<std::size_t, std::size_t> {
        const segments_view view = path_view(path);
        return {static_cast<std::size_t>(view.front().data() - path.data()),
            static_cast<std::size_t>(view.back().data() - path.data())};
    };
    EXPECT_EQ(path_view("/a/b/").front(), "a");
    EXPECT_EQ(path_view("/a/b/").back(), "");
    EXPECT_EQ(ends("/a/b/"), (std::pair<std::size_t, std::size_t>{1, 5}));
    EXPECT_EQ(path_view("a//b").front(), "a");
    EXPECT_EQ(path_view("a//b").back(), "b");
    EXPECT_EQ(path_view("//a").front(), "");
    EXPECT_EQ(path_view("//a").back(), "a");
    EXPECT_EQ(ends("//a"), (std::pair<std::size_t, std::size_t>{1, 2}));
    EXPECT_EQ(path_view("//").back(), "");
    EXPECT_EQ(ends("//"), (std::pair<std::size_t, std::size_t>{1, 2}));
    EXPECT_EQ(path_view("a").front(), "a");
    EXPECT_EQ(path_view("a").back(), "a");
    EXPECT_EQ(path_view("/dir/file.txt").back(), "file.txt");

    for (const std::string& path : uripp_test::all_texts("a/", 6)) {
        const segments_view view = path_view(path);
        if (view.empty()) {
            continue;
        }
        const std::vector<std::string_view> all = segments_of(path);
        EXPECT_EQ(positions(path, {view.front(), view.back()}), positions(path, {all.front(), all.back()})) << path;
    }
}

TEST(segments_view, standard_algorithms_walk_backwards) {
    const segments_view view = path_view("/dir/file%20name.txt");
    EXPECT_EQ(view.decoded().back(), "file name.txt");
    EXPECT_EQ(view.decoded().front(), "dir");
    std::vector<std::string_view> reversed;
    for (const std::string_view segment : view | std::views::reverse) {
        reversed.push_back(segment);
    }
    EXPECT_EQ(reversed, (std::vector<std::string_view>{"file%20name.txt", "dir"}));

    constexpr std::string_view path = "a/b/a/c";
    const segments_view repeated = path_view(path);
    const auto last_a = std::ranges::find_last(repeated, std::string_view{"a"});
    EXPECT_EQ(last_a.begin()->data(), path.data() + 4);
    EXPECT_EQ(last_a.end(), repeated.end());
}

TEST(segments_view, splits_the_path_at_slashes) {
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

TEST(segments_view, count_and_index) {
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

TEST(segments_view, point_into_the_path_even_when_empty) {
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
        it = std::ranges::find(view, std::string_view{"y"});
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
