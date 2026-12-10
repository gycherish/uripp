#include "test_support.hpp"
#include "uripp/error.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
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

static_assert(std::ranges::forward_range<segments_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<segments_ref>, uripp::segments_view::iterator>);

template <class Edit> auto edited(std::string_view text, const Edit& edit) -> outcome {
    return uripp_test::edited(text, [](uri& value) -> segments_ref { return value.segments(); }, edit);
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

} // namespace
