#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/rewrite_params.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace {

using uripp::error;
using uripp::query_rules;
using uripp::detail::key_match_scan;
using uripp::detail::no_position;
using uripp::detail::piece;
using uripp::detail::piece_list;
using uripp::detail::rewrite_params;
using uripp::detail::text_range;
using uripp_test::error_of;
using uripp_test::parsed_offsets;

auto scan_of(std::string_view query, const query_rules& rules, std::string_view key) -> std::array<std::size_t, 4> {
    const key_match_scan scan = uripp::detail::find_key_matches(query, rules, key);
    return {scan.count, scan.first, scan.last, scan.last_key_size};
}

TEST(detail_rewrite_params, find_key_matches_counts_and_places_the_matches) {
    using found = std::array<std::size_t, 4>;
    EXPECT_EQ(scan_of("a=1&b&a=2&a", {}, "a"), (found{3, 0, 10, 1}));
    EXPECT_EQ(scan_of("b&a%3D=1", {}, "a="), (found{1, 2, 2, 4}));
    EXPECT_EQ(
        scan_of("A+B=1&a%20b", {.plus_as_space = true, .case_insensitive_keys = true}, "a b"), (found{2, 0, 6, 5}));
    EXPECT_EQ(scan_of("x;a&a;b", {.semicolon_separator = true}, "a"), (found{2, 2, 4, 1}));
    EXPECT_EQ(scan_of("b=1&ab", {}, "a"), (found{0, no_position, no_position, 0}));
    EXPECT_EQ(scan_of("&", {}, ""), (found{2, 0, 1, 0}));
    EXPECT_EQ(scan_of("", {}, ""), (found{0, no_position, no_position, 0}));
}

TEST(detail_rewrite_params, compact_params_moves_the_kept_parameters_left) {
    const std::string original = "?a=1&b&a=2&c#f";
    const text_range query{.begin = 1, .end = 12};
    const key_match_scan scan = uripp::detail::find_key_matches(uripp::detail::slice(original, query), {}, "a");

    std::string text = original;
    const auto removed = uripp::detail::compact_params(text.data(), query, {}, scan, false);
    EXPECT_EQ(text.substr(1, removed.end - 1), "b&c");

    text = original;
    const auto kept = uripp::detail::compact_params(text.data(), query, {}, scan, true);
    EXPECT_EQ(text.substr(1, kept.end - 1), "a=1&b&c");
    EXPECT_EQ(kept.first_value, (text_range{.begin = 2, .end = 4}));
}

TEST(detail_rewrite_params, compact_params_keeps_the_separator_after_each_kept_parameter) {
    std::string text = "?x;a&y;b";
    const text_range query{.begin = 1, .end = 8};
    const query_rules rules{.semicolon_separator = true};
    const key_match_scan scan = uripp::detail::find_key_matches(uripp::detail::slice(text, query), rules, "a");
    const auto compacted = uripp::detail::compact_params(text.data(), query, rules, scan, false);
    EXPECT_EQ(text.substr(1, compacted.end - 1), "x;y;b");
}

TEST(detail_rewrite_params, without_a_query_or_a_match_changes_nothing) {
    for (const std::string_view input : {"http://h/", "http://h/?", "http://h/?b=1&c#f"}) {
        std::string text{input};
        const auto offsets = uripp::detail::parse_offsets(text);
        ASSERT_TRUE(offsets.has_value());
        const piece_list value{piece{"=1"}};
        for (const piece_list* v : {static_cast<const piece_list*>(nullptr), &value}) {
            const auto rewritten = rewrite_params(text, *offsets, {}, "a", v);
            ASSERT_TRUE(rewritten.has_value());
            EXPECT_EQ(rewritten->erased, 0U);
            EXPECT_EQ(rewritten->offsets, *offsets);
            EXPECT_EQ(text, input);
        }
    }
}

TEST(detail_rewrite_params, counts_what_it_removes) {
    std::string text = "?a=1&b&a=2&a#f";
    auto offsets = uripp::detail::parse_offsets(text);
    ASSERT_TRUE(offsets.has_value());
    const piece_list value{piece{"="}, piece{"x"}};
    auto rewritten = rewrite_params(text, *offsets, {}, "a", &value);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->erased, 2U);
    EXPECT_EQ(text, "?a=x&b#f");
    EXPECT_EQ(rewritten->offsets, uripp::detail::parse_offsets(text));
    rewritten = rewrite_params(text, rewritten->offsets, {}, "b", nullptr);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->erased, 1U);
    EXPECT_EQ(text, "?a=x#f");
    EXPECT_EQ(error_of(rewrite_params(text, rewritten->offsets, {}, "a", nullptr)), std::nullopt);
    EXPECT_EQ(text, "#f");
}

TEST(detail_rewrite_params, setting_within_the_capacity_works_in_place) {
    std::string text = "?a=1&b&a=2#f";
    text.reserve(100);
    const char* const buffer = text.data();
    const piece_list value{piece{"=longer"}};
    const auto rewritten = rewrite_params(text, parsed_offsets(text), {}, "a", &value);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(text, "?a=longer&b#f");
    EXPECT_EQ(text.data(), buffer);
    EXPECT_EQ(rewritten->erased, 1U);
    EXPECT_EQ(rewritten->offsets, uripp::detail::parse_offsets(text));
}

TEST(detail_rewrite_params, a_value_from_the_text_itself_goes_into_a_new_buffer) {
    std::string text = "?a=1&b=22&a=3";
    text.reserve(100);
    const char* const buffer = text.data();
    const std::size_t capacity = text.capacity();
    const piece_list value{piece{std::string_view{text}.substr(6, 3)}};
    const auto rewritten = rewrite_params(text, parsed_offsets(text), {}, "a", &value);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(text, "?a=22&b=22");
    EXPECT_NE(text.data(), buffer);
    EXPECT_EQ(text.capacity(), capacity);
    EXPECT_EQ(rewritten->offsets, uripp::detail::parse_offsets(text));
}

TEST(detail_rewrite_params, a_result_longer_than_max_length_fails_before_writing) {
    // Eight encoded views of one block add up past max_length, so the test allocates only a 24th of it.
    const std::string block((uripp::max_length / 24) + 1, 'x');
    const uripp::charset nothing_allowed{};
    const piece p = piece::encoded(block, nothing_allowed, false);
    const piece_list value{p, p, p, p, p, p, p, p};
    std::string text = "?a=1#f";
    EXPECT_EQ(error_of(rewrite_params(text, parsed_offsets(text), {}, "a", &value)), error::result_too_long);
    EXPECT_EQ(text, "?a=1#f");
}

} // namespace
