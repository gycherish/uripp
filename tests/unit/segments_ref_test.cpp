#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <deque>
#include <initializer_list>
#include <iterator>
#include <list>
#include <memory_resource>
#include <new>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::result;
using uripp::segments_ref;
using uripp::uri;
using uripp_test::allocations_since;
using uripp_test::nth;
using uripp_test::ok;
using uripp_test::ok_at;
using uripp_test::outcome;
using uripp_test::rejected;
using uripp_test::spare;
using uripp_test::tight;
using iterator = segments_ref::iterator;

static_assert(std::ranges::bidirectional_range<segments_ref>);
static_assert(std::ranges::common_range<segments_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<segments_ref>, uripp::segments_view::iterator>);
static_assert(noexcept(std::declval<segments_ref&>().erase(std::declval<iterator>())));
static_assert(noexcept(std::declval<segments_ref&>().erase(std::declval<iterator>(), std::declval<iterator>())));
static_assert(noexcept(std::declval<segments_ref&>().pop_back()));
static_assert(noexcept(std::declval<segments_ref&>().clear()));

/// Whether some edit that takes only groups takes `R`: no overload of these takes a single segment in its place.
template <class R>
concept takes_as_group =
    requires(segments_ref s, iterator pos, R&& group) { s.replace(pos, pos, std::forward<R>(group)); } ||
    requires(segments_ref s, iterator pos, R&& group) { s.replace_decoded(pos, pos, std::forward<R>(group)); } ||
    requires(segments_ref s, R&& group) { s.assign(std::forward<R>(group)); } ||
    requires(segments_ref s, R&& group) { s.assign_decoded(std::forward<R>(group)); };

/// Whether some edit takes `R`, as a group or as a single segment.
template <class R>
concept takes_at_all = takes_as_group<R> || requires(segments_ref s, iterator pos, R&& group) {
    s.insert(pos, std::forward<R>(group));
} || requires(segments_ref s, iterator pos, R&& group) { s.insert_decoded(pos, std::forward<R>(group)); };

/// Whether every group edit takes `R`, in both forms.
template <class R>
concept segment_group_of = requires(segments_ref s, iterator pos, R&& group) {
    { s.insert(pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { s.insert_decoded(pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { s.replace(pos, pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { s.replace_decoded(pos, pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { s.assign(std::forward<R>(group)) } -> std::same_as<result<void>>;
    { s.assign_decoded(std::forward<R>(group)) } -> std::same_as<result<void>>;
};

/// A char_traits other than std::char_traits<char>.
struct other_traits : std::char_traits<char> {};

/// A type that converts to std::string_view but is not one of the element types.
struct convertible_text {
    std::string text{};
    operator std::string_view() const noexcept { return text; }
};

static_assert(segment_group_of<std::vector<std::string>>);
static_assert(segment_group_of<const std::vector<std::string>&>);
static_assert(segment_group_of<std::vector<std::string_view>&>);
static_assert(segment_group_of<std::vector<const char*>>);
static_assert(segment_group_of<std::vector<char*>>);
static_assert(segment_group_of<std::vector<std::pmr::string>>);
static_assert(segment_group_of<std::pmr::vector<std::pmr::string>>);
static_assert(segment_group_of<std::span<char*>>);
static_assert(segment_group_of<std::array<const char*, 2>>);
static_assert(segment_group_of<std::array<std::string_view, 0>>);
static_assert(segment_group_of<std::span<const std::string_view>>);
static_assert(segment_group_of<std::span<std::string, 3>>);
static_assert(segment_group_of<std::initializer_list<std::string>>);
static_assert(segment_group_of<std::initializer_list<std::string_view>>);

static_assert(!takes_at_all<std::list<std::string>>);
static_assert(!takes_at_all<std::deque<std::string_view>>);
static_assert(!takes_at_all<std::ranges::reverse_view<std::ranges::ref_view<std::vector<std::string>>>>);
static_assert(!takes_at_all<std::ranges::transform_view<std::ranges::ref_view<std::vector<std::string>>,
        std::string_view (*)(const std::string&)>>);
static_assert(!takes_at_all<std::vector<std::wstring>>);
static_assert(!takes_at_all<std::vector<std::u8string_view>>);
static_assert(!takes_at_all<std::vector<const char8_t*>>);
static_assert(!takes_at_all<std::vector<std::basic_string<char, other_traits>>>);
static_assert(!takes_at_all<std::vector<convertible_text>>);
static_assert(!takes_at_all<std::vector<std::optional<std::string_view>>>);
static_assert(!takes_at_all<std::vector<std::optional<std::string>>>);
static_assert(!takes_at_all<std::vector<std::pair<std::string_view, std::string_view>>>);
static_assert(!takes_at_all<std::vector<const std::string_view*>>);
static_assert(!takes_at_all<std::vector<uripp::param_view>>);
// A text is not a group of segments: insert takes it as a single segment.
static_assert(!takes_as_group<std::string> && takes_at_all<std::string>);
static_assert(!takes_as_group<std::string_view> && takes_at_all<std::string_view>);
static_assert(!takes_as_group<const char*> && takes_at_all<const char*>);
static_assert(!takes_at_all<std::vector<char>>);

template <class Edit> auto edited(std::string_view text, const Edit& edit) -> outcome {
    return uripp_test::edited(text, [](uri& value) -> segments_ref { return value.segments(); }, edit);
}

/// The segments of the path of `text`.
auto segments_of(std::string_view text) -> std::vector<std::string_view> {
    const uripp::segments_view segments = uripp_test::view_of(text).segments();
    return {segments.begin(), segments.end()};
}

TEST(segments_ref, reads_the_path) {
    uri u = tight("/a/b%2Fc/");
    const segments_ref segments = u.segments();
    EXPECT_EQ(segments.size(), 3U);
    EXPECT_FALSE(segments.empty());
    EXPECT_TRUE(segments.is_absolute());
    EXPECT_EQ(segments[1], "b%2Fc");
    EXPECT_EQ(std::vector<std::string_view>(segments.begin(), segments.end()),
        (std::vector<std::string_view>{"a", "b%2Fc", ""}));
    const auto decoded = segments.decoded();
    EXPECT_EQ(std::vector<std::string>(decoded.begin(), decoded.end()), (std::vector<std::string>{"a", "b/c", ""}));
    EXPECT_TRUE(uri{}.segments().empty());
}

TEST(segments_ref, front_and_back) {
    uri u = tight("/a/b%2Fc/");
    const segments_ref segments = u.segments();
    EXPECT_EQ(segments.front(), "a");
    EXPECT_EQ(segments.back(), "");
    ASSERT_TRUE(u.set_path("x:y").has_value());
    EXPECT_EQ(segments.front(), ".");
    EXPECT_EQ(segments.back(), "x:y");
    EXPECT_EQ(uripp_test::walked_backward(segments), (std::vector<std::string_view>{"x:y", "."}));
}

TEST(segments_ref, reflects_changes_made_through_the_uri) {
    uri u = tight("/a/b%2Fc/");
    const segments_ref segments = u.segments();
    ASSERT_TRUE(u.set_path("x").has_value());
    EXPECT_EQ(segments.size(), 1U);
    EXPECT_FALSE(segments.is_absolute());
}

TEST(segments_ref, examples) {
    EXPECT_EQ(edited("http://h/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x"); }),
        ok_at("http://h/x/a/b", 0));
    EXPECT_EQ(edited("http://h/a/b", [](segments_ref& s) -> result<void> { return s.push_back_decoded("c/d"); }),
        ok("http://h/a/b/c%2Fd"));
    EXPECT_EQ(edited("http://h", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), ok("http://h/a"));
    EXPECT_EQ(edited("a/b:c", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("./b:c", 1));
    EXPECT_EQ(
        edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), ok_at("/.//a", 1));
    EXPECT_EQ(edited("a//b", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at(".//b", 1));
    EXPECT_EQ(edited("./a:b", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("./a:b", 1));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("/", 0));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> void { s.clear(); }), ok("/"));
    EXPECT_EQ(edited("x/y", [](segments_ref& s) -> result<void> { return s.push_back("a/b"); }),
        rejected("x/y", error::invalid_character));
}

TEST(segments_ref, a_single_empty_segment_cannot_be_written) {
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), ""); }), ok_at("", 0));
    EXPECT_EQ(edited("/", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), ok_at("/", 0));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("/", 0));
    EXPECT_EQ(edited("http://h/a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }),
        ok_at("http://h/", 0));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }), ok_at("", 0));
}

TEST(segments_ref, erasing_a_dot_the_library_put_in_front_puts_it_back) {
    for (const std::string_view text : {"./a:b", "/.//a", ".//b"}) {
        EXPECT_EQ(
            edited(text, [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at(std::string{text}, 1));
        EXPECT_EQ(edited(text, [](segments_ref& s) -> void { s.clear(); }).text, text.starts_with('/') ? "/" : "");
    }
}

TEST(segments_ref, insert) {
    EXPECT_EQ(edited("/a/c", [](segments_ref& s) -> result<iterator> { return s.insert(nth(s, 1), "b"); }),
        ok_at("/a/b/c", 1));
    EXPECT_EQ(
        edited("/a/c", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), "d"); }), ok_at("/a/c/d", 2));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x:y"); }),
        ok_at("./x:y/a", 1));
    EXPECT_EQ(edited("s:a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x:y"); }),
        ok_at("s:x:y/a", 0));
    EXPECT_EQ(
        edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), ok_at(".//a", 1));
    EXPECT_EQ(edited("http://h/", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x"); }),
        ok_at("http://h/x", 0));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.begin(), ".."); }),
        ok_at("/../a", 0));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.end(), "b c/%"); }),
        ok_at("/a/b%20c%2F%25", 1));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "%zz"); }),
        rejected("/a", error::invalid_percent_encoding));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "a?b"); }),
        rejected("/a", error::invalid_character));
}

TEST(segments_ref, push_back) {
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), ok("a"));
    EXPECT_EQ(edited("/", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), ok("/a"));
    EXPECT_EQ(edited("a/", [](segments_ref& s) -> result<void> { return s.push_back("b"); }), ok("a//b"));
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<void> { return s.push_back("a:b"); }), ok("./a:b"));
    EXPECT_EQ(edited("a?q#f", [](segments_ref& s) -> result<void> { return s.push_back("b"); }), ok("a/b?q#f"));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.push_back_decoded("%"); }), ok("/a/%25"));
}

TEST(segments_ref, replace) {
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), "x"); }),
        ok_at("/a/x/c", 1));
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> result<iterator> { return s.replace_decoded(nth(s, 1), "x/y"); }),
        ok_at("/a/x%2Fy/c", 1));
    EXPECT_EQ(edited("a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), "x:y"); }),
        ok_at("./x:y/b", 1));
    EXPECT_EQ(
        edited("a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }), ok_at(".//b", 1));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }),
        ok_at("/.//b", 1));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), "a b"); }),
        rejected("/a/b", error::invalid_character));
}

TEST(segments_ref, erase) {
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1)); }), ok_at("/a/c", 1));
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> iterator { return s.erase(nth(s, 2)); }), ok_at("/a/b", 2));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("", 0));
    EXPECT_EQ(
        edited("http://h/a", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("http://h/", 0));
    EXPECT_EQ(edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1), nth(s, 3)); }),
        ok_at("/a/d", 1));
    EXPECT_EQ(
        edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(nth(s, 2), s.end()); }), ok_at("/a/b", 2));
    EXPECT_EQ(
        edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(s.begin(), s.end()); }), ok_at("/", 0));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1), nth(s, 1)); }), ok_at("/a/b", 1));
    EXPECT_EQ(edited("s:a/b:c", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), ok_at("s:b:c", 0));
    EXPECT_EQ(
        edited("a/b/c?q", [](segments_ref& s) -> iterator { return s.erase(s.begin(), nth(s, 2)); }), ok_at("c?q", 0));
}

TEST(segments_ref, pop_back_and_clear) {
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> void { s.pop_back(); }), ok("/a"));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> void { s.pop_back(); }), ok("/"));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> void { s.pop_back(); }), ok(""));
    EXPECT_EQ(edited("a/", [](segments_ref& s) -> void { s.pop_back(); }), ok("a"));
    EXPECT_EQ(edited("http://h/a#f", [](segments_ref& s) -> void { s.pop_back(); }), ok("http://h/#f"));
    EXPECT_EQ(edited("a/b/c", [](segments_ref& s) -> void { s.clear(); }), ok(""));
    EXPECT_EQ(edited("http://h/a/b?q", [](segments_ref& s) -> void { s.clear(); }), ok("http://h/?q"));
    EXPECT_EQ(edited("", [](segments_ref& s) -> void { s.clear(); }), ok(""));
}

TEST(segments_ref, an_input_may_refer_to_the_value_itself) {
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<void> { return s.push_back(s[0]); }), ok("/a/b/a"));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), s[1]); }),
        ok_at("/b/a/b", 0));
    EXPECT_EQ(edited("/ab/c", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), s[0]); }),
        ok_at("/ab/ab", 1));
    EXPECT_EQ(edited("/a%20b", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.end(), s[0]); }),
        ok_at("/a%20b/a%2520b", 1));
}

TEST(segments_ref, erasing_never_allocates) {
    uri u = tight("https://example.com/one/two/three/four/five/six");
    segments_ref segments = u.segments();
    const allocations_since counter;
    segments.erase(segments.begin());
    segments.erase(std::next(segments.begin()), std::next(segments.begin(), 3));
    segments.pop_back();
    segments.clear();
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/");
}

TEST(segments_ref, appending_within_the_capacity_does_not_allocate) {
    uri u = spare("https://example.com/one/two/three/four");
    segments_ref segments = u.segments();
    const allocations_since counter;
    ASSERT_TRUE(segments.push_back("five").has_value());
    ASSERT_TRUE(segments.push_back_decoded("six seven").has_value());
    ASSERT_TRUE(segments.insert(segments.begin(), "zero").has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/zero/one/two/three/four/five/six%20seven");
}

TEST(segments_ref, group_examples) {
    EXPECT_EQ(
        edited("http://h/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), {"x", "y"}); }),
        ok_at("http://h/x/y/a/b", 0));
    EXPECT_EQ(edited("http://h/a/b/c",
                  [](segments_ref& s) -> result<iterator> {
                      return s.replace(std::ranges::next(s.begin()), s.end(), {"x"});
                  }),
        ok_at("http://h/a/x", 1));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.assign_decoded({"a b", "c/d"}); }),
        ok("/a%20b/c%2Fd"));
    EXPECT_EQ(
        edited("http://h", [](segments_ref& s) -> result<void> { return s.assign({"", "x"}); }), ok("http://h//x"));
    EXPECT_EQ(segments_of("http://h//x"), (std::vector<std::string_view>{"", "x"}));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), {"", "x"}); }),
        ok_at(".//x/a", 1));
    EXPECT_EQ(segments_of(".//x/a"), (std::vector<std::string_view>{".", "", "x", "a"}));
    EXPECT_EQ(edited("x/y", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {"a", "b/c"}); }),
        rejected("x/y", error::invalid_character));
}

TEST(segments_ref, group_edits) {
    EXPECT_EQ(edited("/a/d", [](segments_ref& s) -> result<iterator> { return s.insert(nth(s, 1), {"b", "c"}); }),
        ok_at("/a/b/c/d", 1));
    EXPECT_EQ(
        edited("", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {"a", "b"}); }), ok_at("a/b", 0));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {"b", "c"}); }),
        ok_at("a/b/c", 1));
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {"x:y", "z"}); }),
        ok_at("./x:y/z", 1));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), {"", "x"}); }),
        ok_at("/.//x/a", 1));
    EXPECT_EQ(edited("http://h", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {"", "x"}); }),
        ok_at("http://h//x", 0));
    EXPECT_EQ(
        edited("/a/b/c/d", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), nth(s, 3), {"x"}); }),
        ok_at("/a/x/d", 1));
    EXPECT_EQ(edited("/a/b",
                  [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), nth(s, 1), {"x", "y", "z"}); }),
        ok_at("/x/y/z/b", 0));
    EXPECT_EQ(
        edited("a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), s.end(), {"", "x"}); }),
        ok_at(".//x", 1));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), s.end(), {"", "x"}); }),
        ok_at("/.//x", 1));
    EXPECT_EQ(
        edited("/a/b",
            [](segments_ref& s) -> result<iterator> { return s.replace_decoded(s.begin(), s.end(), {"?", "#"}); }),
        ok_at("/%3F/%23", 0));
    EXPECT_EQ(
        edited("a/b?q#f", [](segments_ref& s) -> result<void> { return s.assign({"x", "y:z"}); }), ok("x/y:z?q#f"));
    EXPECT_EQ(edited("a/b", [](segments_ref& s) -> result<void> { return s.assign({"x:y", "z"}); }), ok("./x:y/z"));
    EXPECT_EQ(edited("s:a/b", [](segments_ref& s) -> result<void> { return s.assign({"x:y", "z"}); }), ok("s:x:y/z"));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<void> { return s.assign({"x"}); }), ok("/x"));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.assign_decoded({".", "..", "%"}); }),
        ok("/./../%25"));
    EXPECT_EQ(
        edited("/a", [](segments_ref& s) -> result<void> { return s.assign({"%2e", "b%2Fc"}); }), ok("/%2e/b%2Fc"));
}

TEST(segments_ref, a_group_with_an_invalid_segment_fails_with_its_error) {
    EXPECT_EQ(
        edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), {"x", "%zz", "a b"}); }),
        rejected("/a", error::invalid_percent_encoding));
    EXPECT_EQ(
        edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), {"x", "a b", "%zz"}); }),
        rejected("/a", error::invalid_character));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), s.end(), {"?"}); }),
        rejected("/a", error::invalid_character));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.assign({"ok", "#"}); }),
        rejected("/a", error::invalid_character));
    // The decoded form encodes what the original form refuses.
    EXPECT_EQ(edited("/a",
                  [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.begin(), {"x", "%zz", "a b"}); }),
        ok_at("/x/%25zz/a%20b/a", 0));
}

TEST(segments_ref, a_single_empty_segment_cannot_be_written_by_a_group) {
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {""}); }), ok_at("", 0));
    EXPECT_EQ(edited("/", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {""}); }), ok_at("/", 0));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<void> { return s.assign({""}); }), ok(""));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.assign({""}); }), ok("/"));
    EXPECT_EQ(
        edited("http://h/a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), s.end(), {""}); }),
        ok_at("http://h/", 0));
}

TEST(segments_ref, an_empty_group_or_range) {
    const std::vector<std::string> none;
    EXPECT_EQ(edited("/a/b", [&none](segments_ref& s) -> result<iterator> { return s.insert(nth(s, 1), none); }),
        ok_at("/a/b", 1));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), {}); }), ok_at("/a/b", 2));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.begin(), {}); }),
        ok_at("a", 0));
    // An empty group erases a range, and a range that is empty takes a group as insert does.
    EXPECT_EQ(
        edited("/a/b/c", [&none](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), s.end(), none); }),
        ok_at("/a", 1));
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), nth(s, 2), {}); }),
        ok_at("/c", 0));
    EXPECT_EQ(
        edited("/a/b", [&none](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), nth(s, 1), none); }),
        ok_at("/a/b", 1));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.end(), s.end(), {}); }),
        ok_at("/a/b", 2));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), s.begin(), {"x"}); }),
        ok_at("/x/a/b", 0));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.end(), s.end(), {"x", "y"}); }),
        ok_at("/a/b/x/y", 2));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> iterator { return s.erase(s.end(), s.end()); }), ok_at("/a/b", 2));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> iterator { return s.erase(s.begin(), s.begin()); }), ok_at("/a/b", 0));
    EXPECT_EQ(edited("", [](segments_ref& s) -> iterator { return s.erase(s.begin(), s.end()); }), ok_at("", 0));
    // A last empty segment starts where end() does, and comes before it.
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(s.end(), s.end()); }), ok_at("/a/", 2));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1), s.end()); }), ok_at("/a", 1));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), s.end(), {"x"}); }),
        ok_at("/a/x", 1));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> result<iterator> { return s.replace(s.end(), s.end(), {"x"}); }),
        ok_at("/a//x", 2));
    EXPECT_EQ(edited("/a/b", [&none](segments_ref& s) -> result<void> { return s.assign(none); }), ok("/"));
    EXPECT_EQ(edited("a/b", [](segments_ref& s) -> result<void> { return s.assign_decoded({}); }), ok(""));
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<void> { return s.assign({}); }), ok(""));
}

TEST(segments_ref, a_group_is_any_contiguous_range_of_texts) {
    std::string x = "x";
    std::string y = "y:z";
    const std::vector<std::string> strings{x, y};
    const std::vector<std::string_view> views{x, y};
    const std::vector<const char*> pointers{x.c_str(), y.c_str()};
    const std::vector<char*> mutable_pointers{x.data(), y.data()};
    const std::array<const char*, 2> array{"x", "y:z"};
    const std::span<const std::string_view> span{views};
    const std::vector<std::pmr::string> pmr_strings{"x", "y:z"};
    const std::initializer_list<std::string> list{"x", "y:z"};
    const auto inserts = [](const auto& group) -> outcome {
        return edited("/a", [&group](segments_ref& s) -> result<iterator> { return s.insert(s.end(), group); });
    };
    const outcome expected = ok_at("/a/x/y:z", 1);
    EXPECT_EQ(inserts(strings), expected);
    EXPECT_EQ(inserts(views), expected);
    EXPECT_EQ(inserts(pointers), expected);
    EXPECT_EQ(inserts(mutable_pointers), expected);
    EXPECT_EQ(inserts(array), expected);
    EXPECT_EQ(inserts(span), expected);
    EXPECT_EQ(inserts(pmr_strings), expected);
    EXPECT_EQ(inserts(list), expected);
    EXPECT_EQ(edited("/a",
                  [](segments_ref& s) -> result<iterator> {
                      return s.insert(s.end(), std::vector<std::string>{"x", "y:z"});
                  }),
        expected);
    EXPECT_EQ(edited("/a",
                  [&views](segments_ref& s) -> result<iterator> {
                      return s.insert_decoded(s.begin(), std::vector<std::string>(views.begin(), views.end()));
                  }),
        ok_at("/x/y:z/a", 0));
    EXPECT_EQ(
        edited("/a",
            [&pointers](segments_ref& s) -> result<void> { return s.assign_decoded(std::span{pointers}.last(1)); }),
        ok("/y:z"));
}

TEST(segments_ref, a_group_may_refer_to_the_value_itself) {
    EXPECT_EQ(edited("/a/b",
                  [](segments_ref& s) -> result<iterator> {
                      const std::vector<std::string_view> own(s.begin(), s.end());
                      return s.insert(s.begin(), own);
                  }),
        ok_at("/a/b/a/b", 0));
    EXPECT_EQ(edited("/a/b/c",
                  [](segments_ref& s) -> result<iterator> {
                      const std::vector<std::string_view> own(s.begin(), s.end());
                      return s.replace(nth(s, 1), s.end(), own);
                  }),
        ok_at("/a/a/b/c", 1));
    EXPECT_EQ(edited("/a/bb/ccc", [](segments_ref& s) -> result<void> { return s.assign({s[2], s[1], s[0]}); }),
        ok("/ccc/bb/a"));
    EXPECT_EQ(
        edited("/a%20b", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.end(), {s[0], s[0]}); }),
        ok_at("/a%20b/a%2520b/a%2520b", 1));
    // A group may hold any text of the value, not only its segments.
    uri u = tight("http://h/p?x=1#f");
    const std::vector<std::string_view> group{u.query(), u.fragment(), u.scheme()};
    ASSERT_TRUE(u.segments().assign(group).has_value());
    EXPECT_EQ(u.text(), "http://h/x=1/f/http?x=1#f");
    EXPECT_TRUE(uripp_test::consistent(u));
}

TEST(segments_ref, a_pointer_to_the_nul_after_the_text_is_an_empty_segment) {
    // The NUL that ends the text of the value also ends the element, so a value that grows in place must not overwrite
    // it before the element is read again.
    std::array<uri, 4> values{tight(""), spare(""), tight("http://h"), spare("http://h")};
    for (uri& u : values) {
        const std::string before{u.text()};
        const std::array<const char*, 2> group{u.c_str() + u.text().size(), "x"};
        ASSERT_TRUE(u.segments().assign(group).has_value()) << before;
        EXPECT_EQ(u.text(), before.empty() ? ".//x" : before + "//x");
        EXPECT_TRUE(uripp_test::consistent(u)) << before;
    }
}

TEST(segments_ref, a_group_edit_allocates_only_beyond_the_capacity_or_when_it_refers_to_the_value) {
    uri u = spare("https://example.com/a/b");
    segments_ref segments = u.segments();
    const std::vector<std::string> group{"one", "two", "three"};
    const allocations_since counter;
    ASSERT_TRUE(segments.insert(segments.begin(), group).has_value());
    ASSERT_TRUE(segments.replace(segments.begin(), std::next(segments.begin()), {"zero", "one"}).has_value());
    ASSERT_TRUE(segments.assign_decoded(group).has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/one/two/three");

    const std::vector<std::string_view> own(segments.begin(), segments.end());
    const allocations_since aliasing;
    ASSERT_TRUE(segments.insert(segments.end(), own).has_value());
    EXPECT_EQ(aliasing.large(), 1U);
    EXPECT_EQ(u.text(), "https://example.com/one/two/three/one/two/three");

    uri v = tight("https://example.com/a");
    ASSERT_LT(v.capacity(), v.text().size() + 14);
    const allocations_since growth;
    ASSERT_TRUE(v.segments().insert(v.segments().begin(), group).has_value());
    EXPECT_EQ(growth.large(), 1U);
    EXPECT_EQ(v.text(), "https://example.com/one/two/three/a");
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
TEST(segments_ref, a_group_edit_whose_allocation_fails_throws_and_leaves_the_value_unchanged) {
    uri u = tight("https://example.com/a?q#f");
    const uri before = u;
    const std::vector<std::string> group{"one", "two", "three"};
    segments_ref segments = u.segments();
    uripp_test::fail_next_large_allocation();
    EXPECT_THROW(
        { [[maybe_unused]] const result<iterator> r = segments.insert(segments.begin(), group); }, std::bad_alloc);
    EXPECT_EQ(u.text(), before.text());
    EXPECT_EQ(uripp::detail::access::offsets_of(u), uripp::detail::access::offsets_of(before));
}
#endif

TEST(segments_ref, random_edits_write_what_they_write_and_keep_the_rest) {
    for (const std::string& input : uripp_test::edit_inputs(false, 3000)) {
        ASSERT_EQ(uripp_test::edit_mismatch(input), std::nullopt);
    }
}

} // namespace
