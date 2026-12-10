#include "test_support.hpp"
#include "uripp/error.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <iterator>
#include <optional>
#include <ostream>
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
using uripp_test::consistent;
using uripp_test::spare;
using uripp_test::tight;
using iterator = segments_ref::iterator;

static_assert(std::ranges::forward_range<segments_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<segments_ref>, uripp::segments_view::iterator>);

/// What an edit of the segments leaves: the text, the error, and the index of the segment its iterator points to,
/// the number of segments for end().
struct outcome {
    std::string text;
    std::optional<error> failed;
    std::optional<std::size_t> at;

    friend auto operator==(const outcome& a, const outcome& b) -> bool = default;

    friend auto operator<<(std::ostream& os, const outcome& o) -> std::ostream& {
        os << '"' << o.text << '"';
        if (o.failed) {
            os << " error " << static_cast<int>(*o.failed);
        }
        if (o.at) {
            os << " at " << *o.at;
        }
        return os;
    }
};

auto index_of(const segments_ref& segments, iterator it) -> std::size_t {
    std::size_t i = 0;
    for (iterator x = segments.begin(); x != it && x != segments.end(); ++x) {
        ++i;
    }
    return i;
}

/// Runs `edit` on the segments of the value of `text`, once without and once with capacity to spare; both must end
/// alike, keep the invariant, and leave the value unchanged on failure.
template <class Edit> auto edited(std::string_view text, const Edit& edit) -> outcome {
    const auto run = [&edit](uri value) -> outcome {
        const uri before = value;
        segments_ref segments = value.segments();
        outcome o;
        using result_type = std::invoke_result_t<const Edit&, segments_ref&>;
        if constexpr (std::is_same_v<result_type, iterator>) {
            o.at = index_of(segments, edit(segments));
        } else if constexpr (std::is_same_v<result_type, result<iterator>>) {
            const result<iterator> r = edit(segments);
            if (r) {
                o.at = index_of(segments, *r);
            } else {
                o.failed = r.error();
            }
        } else if constexpr (std::is_same_v<result_type, result<void>>) {
            const result<void> r = edit(segments);
            if (!r) {
                o.failed = r.error();
            }
        } else {
            edit(segments);
        }
        o.text = value.text();
        EXPECT_TRUE(consistent(value)) << value.text();
        if (o.failed) {
            EXPECT_EQ(value, before);
        }
        return o;
    };
    const outcome a = run(tight(text));
    const outcome b = run(spare(text));
    EXPECT_EQ(a, b) << text;
    return b;
}

auto at(std::string text, std::size_t index) -> outcome {
    return outcome{.text = std::move(text), .failed = std::nullopt, .at = index};
}

auto plain(std::string text) -> outcome { return outcome{.text = std::move(text), .failed = std::nullopt, .at = {}}; }

auto failed(std::string text, error e) -> outcome {
    return outcome{.text = std::move(text), .failed = e, .at = std::nullopt};
}

/// The iterator to segment `i`.
auto nth(const segments_ref& segments, std::size_t i) -> iterator {
    return std::next(segments.begin(), static_cast<std::iter_difference_t<iterator>>(i));
}

// Reading (design section 6.2)

TEST(segments_ref, reads_the_current_path) {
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
    // It holds no data: a change made elsewhere shows.
    ASSERT_TRUE(u.set_path("x").has_value());
    EXPECT_EQ(segments.size(), 1U);
    EXPECT_FALSE(segments.is_absolute());
    EXPECT_TRUE(uri{}.segments().empty());
}

// Editing (design sections 6.3 and 6.4)

TEST(segments_ref, examples_of_the_design) {
    EXPECT_EQ(edited("http://h/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x"); }),
        at("http://h/x/a/b", 0));
    EXPECT_EQ(edited("http://h/a/b", [](segments_ref& s) -> result<void> { return s.push_back_decoded("c/d"); }),
        plain("http://h/a/b/c%2Fd"));
    EXPECT_EQ(
        edited("http://h", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), plain("http://h/a"));
    EXPECT_EQ(edited("a/b:c", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("./b:c", 1));
    EXPECT_EQ(
        edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), at("/.//a", 1));
    EXPECT_EQ(edited("a//b", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at(".//b", 1));
    EXPECT_EQ(edited("./a:b", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("./a:b", 1));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("/", 0));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> void { s.clear(); }), plain("/"));
    EXPECT_EQ(edited("x/y", [](segments_ref& s) -> result<void> { return s.push_back("a/b"); }),
        failed("x/y", error::invalid_character));
}

TEST(segments_ref, a_single_empty_segment_cannot_be_written) {
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), ""); }), at("", 0));
    EXPECT_EQ(edited("/", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), at("/", 0));
    EXPECT_EQ(edited("/a/", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("/", 0));
    EXPECT_EQ(edited("http://h/a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }),
        at("http://h/", 0));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }), at("", 0));
}

TEST(segments_ref, erasing_a_dot_the_library_put_in_front_puts_it_back) {
    for (const std::string_view text : {"./a:b", "/.//a", ".//b"}) {
        EXPECT_EQ(
            edited(text, [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at(std::string{text}, 1));
        EXPECT_EQ(edited(text, [](segments_ref& s) -> void { s.clear(); }).text, text.starts_with('/') ? "/" : "");
    }
}

TEST(segments_ref, insert) {
    EXPECT_EQ(
        edited("/a/c", [](segments_ref& s) -> result<iterator> { return s.insert(nth(s, 1), "b"); }), at("/a/b/c", 1));
    EXPECT_EQ(
        edited("/a/c", [](segments_ref& s) -> result<iterator> { return s.insert(s.end(), "d"); }), at("/a/c/d", 2));
    EXPECT_EQ(
        edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x:y"); }), at("./x:y/a", 1));
    EXPECT_EQ(edited("s:a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x:y"); }),
        at("s:x:y/a", 0));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), ""); }), at(".//a", 1));
    EXPECT_EQ(edited("http://h/", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "x"); }),
        at("http://h/x", 0));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.begin(), ".."); }),
        at("/../a", 0));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.end(), "b c/%"); }),
        at("/a/b%20c%2F%25", 1));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "%zz"); }),
        failed("/a", error::invalid_percent_encoding));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), "a?b"); }),
        failed("/a", error::invalid_character));
}

TEST(segments_ref, push_back) {
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), plain("a"));
    EXPECT_EQ(edited("/", [](segments_ref& s) -> result<void> { return s.push_back("a"); }), plain("/a"));
    EXPECT_EQ(edited("a/", [](segments_ref& s) -> result<void> { return s.push_back("b"); }), plain("a//b"));
    EXPECT_EQ(edited("", [](segments_ref& s) -> result<void> { return s.push_back("a:b"); }), plain("./a:b"));
    EXPECT_EQ(edited("a?q#f", [](segments_ref& s) -> result<void> { return s.push_back("b"); }), plain("a/b?q#f"));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> result<void> { return s.push_back_decoded("%"); }), plain("/a/%25"));
}

TEST(segments_ref, replace) {
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), "x"); }),
        at("/a/x/c", 1));
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> result<iterator> { return s.replace_decoded(nth(s, 1), "x/y"); }),
        at("/a/x%2Fy/c", 1));
    EXPECT_EQ(edited("a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), "x:y"); }),
        at("./x:y/b", 1));
    EXPECT_EQ(
        edited("a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }), at(".//b", 1));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), ""); }), at("/.//b", 1));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.replace(s.begin(), "a b"); }),
        failed("/a/b", error::invalid_character));
}

TEST(segments_ref, erase) {
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1)); }), at("/a/c", 1));
    EXPECT_EQ(edited("/a/b/c", [](segments_ref& s) -> iterator { return s.erase(nth(s, 2)); }), at("/a/b", 2));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("", 0));
    EXPECT_EQ(edited("http://h/a", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("http://h/", 0));
    EXPECT_EQ(
        edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1), nth(s, 3)); }), at("/a/d", 1));
    EXPECT_EQ(
        edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(nth(s, 2), s.end()); }), at("/a/b", 2));
    EXPECT_EQ(edited("/a/b/c/d", [](segments_ref& s) -> iterator { return s.erase(s.begin(), s.end()); }), at("/", 0));
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> iterator { return s.erase(nth(s, 1), nth(s, 1)); }), at("/a/b", 1));
    EXPECT_EQ(edited("s:a/b:c", [](segments_ref& s) -> iterator { return s.erase(s.begin()); }), at("s:b:c", 0));
    EXPECT_EQ(
        edited("a/b/c?q", [](segments_ref& s) -> iterator { return s.erase(s.begin(), nth(s, 2)); }), at("c?q", 0));
}

TEST(segments_ref, pop_back_and_clear) {
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> void { s.pop_back(); }), plain("/a"));
    EXPECT_EQ(edited("/a", [](segments_ref& s) -> void { s.pop_back(); }), plain("/"));
    EXPECT_EQ(edited("a", [](segments_ref& s) -> void { s.pop_back(); }), plain(""));
    EXPECT_EQ(edited("a/", [](segments_ref& s) -> void { s.pop_back(); }), plain("a"));
    EXPECT_EQ(edited("http://h/a#f", [](segments_ref& s) -> void { s.pop_back(); }), plain("http://h/#f"));
    EXPECT_EQ(edited("a/b/c", [](segments_ref& s) -> void { s.clear(); }), plain(""));
    EXPECT_EQ(edited("http://h/a/b?q", [](segments_ref& s) -> void { s.clear(); }), plain("http://h/?q"));
    EXPECT_EQ(edited("", [](segments_ref& s) -> void { s.clear(); }), plain(""));
}

TEST(segments_ref, an_input_may_refer_to_the_value_itself) {
    EXPECT_EQ(edited("/a/b", [](segments_ref& s) -> result<void> { return s.push_back(s[0]); }), plain("/a/b/a"));
    EXPECT_EQ(
        edited("/a/b", [](segments_ref& s) -> result<iterator> { return s.insert(s.begin(), s[1]); }), at("/b/a/b", 0));
    EXPECT_EQ(edited("/ab/c", [](segments_ref& s) -> result<iterator> { return s.replace(nth(s, 1), s[0]); }),
        at("/ab/ab", 1));
    EXPECT_EQ(edited("/a%20b", [](segments_ref& s) -> result<iterator> { return s.insert_decoded(s.end(), s[0]); }),
        at("/a%20b/a%2520b", 1));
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
