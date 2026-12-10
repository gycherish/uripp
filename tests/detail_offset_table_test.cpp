#include "test_support.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>
#include <string_view>

namespace uripp::detail {

inline auto PrintTo(const text_range& r, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << "[" << r.begin << ", " << r.end << ")";
}

} // namespace uripp::detail

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::detail::component;
using uripp::detail::offset_table;
using uripp::detail::parse_offsets;
using uripp::detail::text_range;
using uripp_test::all_components;
using uripp_test::ends_of;
using uripp_test::error_of;

TEST(detail_offset_table, offset_table_ends_match_the_design_examples) {
    const auto ends = [](std::string_view text) -> std::array<std::size_t, 7> {
        const auto table = parse_offsets(text);
        EXPECT_TRUE(table.has_value()) << text;
        return table ? ends_of(*table, text.size()) : std::array<std::size_t, 7>{};
    };
    EXPECT_EQ(ends("http://u:p@h:80/a?q#f"), (std::array<std::size_t, 7>{5, 8, 11, 12, 15, 17, 19}));
    EXPECT_EQ(ends("qemu:///system"), (std::array<std::size_t, 7>{5, 7, 7, 7, 7, 14, 14}));
    EXPECT_EQ(ends("mailto:a@example.org"), (std::array<std::size_t, 7>{7, 7, 7, 7, 7, 20, 20}));
}

TEST(detail_offset_table, offset_table_is_32_bytes_and_defaults_to_the_empty_text) {
    static_assert(sizeof(offset_table) == 32);
    const offset_table empty;
    EXPECT_EQ(parse_offsets(""), empty);
    EXPECT_EQ(empty.host_kind(), host_kind::none);
    for (const component c : all_components) {
        EXPECT_EQ(empty.has(c, 0), c == component::path);
        EXPECT_EQ(empty.range(c, 0), (text_range{.begin = 0, .end = 0}));
    }
}

TEST(detail_offset_table, offset_tables_compare_equal_when_every_field_is_equal) {
    EXPECT_EQ(parse_offsets("http://h/a"), parse_offsets("http://h/b"));
    EXPECT_NE(parse_offsets("http://h/a"), parse_offsets("http://h/ab"));
    EXPECT_NE(parse_offsets("http://1.2.3.4/"), parse_offsets("http://1.2.3.x/"));
}

TEST(detail_offset_table, ranges_of_every_component) {
    constexpr std::string_view text = "http://u:p@h:80/a?q#f";
    const auto table = parse_offsets(text);
    ASSERT_TRUE(table.has_value());
    const auto range = [&](component c) -> text_range { return table->range(c, text.size()); };
    EXPECT_EQ(range(component::scheme), (text_range{.begin = 0, .end = 4}));
    EXPECT_EQ(range(component::authority), (text_range{.begin = 7, .end = 15}));
    EXPECT_EQ(range(component::userinfo), (text_range{.begin = 7, .end = 10}));
    EXPECT_EQ(range(component::user), (text_range{.begin = 7, .end = 8}));
    EXPECT_EQ(range(component::password), (text_range{.begin = 9, .end = 10}));
    EXPECT_EQ(range(component::host), (text_range{.begin = 11, .end = 12}));
    EXPECT_EQ(range(component::port), (text_range{.begin = 13, .end = 15}));
    EXPECT_EQ(range(component::path), (text_range{.begin = 15, .end = 17}));
    EXPECT_EQ(range(component::query), (text_range{.begin = 18, .end = 19}));
    EXPECT_EQ(range(component::fragment), (text_range{.begin = 20, .end = 21}));
    for (const component c : all_components) {
        EXPECT_TRUE(table->has(c, text.size()));
    }
}

TEST(detail_offset_table, missing_components_have_empty_ranges_at_the_start_of_their_parts) {
    constexpr std::string_view text = "a:/p";
    const auto table = parse_offsets(text);
    ASSERT_TRUE(table.has_value());
    const auto range = [&](component c) -> text_range { return table->range(c, text.size()); };
    EXPECT_EQ(range(component::authority), (text_range{.begin = 2, .end = 2}));
    EXPECT_EQ(range(component::userinfo), (text_range{.begin = 2, .end = 2}));
    EXPECT_EQ(range(component::password), (text_range{.begin = 2, .end = 2}));
    EXPECT_EQ(range(component::host), (text_range{.begin = 2, .end = 2}));
    EXPECT_EQ(range(component::port), (text_range{.begin = 2, .end = 2}));
    EXPECT_EQ(range(component::query), (text_range{.begin = 4, .end = 4}));
    EXPECT_EQ(range(component::fragment), (text_range{.begin = 4, .end = 4}));

    // A userinfo without ':' has no password; its empty range is at the '@'.
    const auto with_user = parse_offsets("//u@h");
    ASSERT_TRUE(with_user.has_value());
    EXPECT_FALSE(with_user->has(component::password, 5));
    EXPECT_EQ(with_user->range(component::password, 5), (text_range{.begin = 3, .end = 3}));
    EXPECT_TRUE(with_user->slice(component::password, "//u@h").empty());
}

TEST(detail_offset_table, to_offset_narrows_up_to_max_length) {
    using uripp::detail::to_offset;
    EXPECT_EQ(to_offset(0, error::input_too_long), 0U);
    EXPECT_EQ(to_offset(uripp::max_length, error::result_too_long), static_cast<std::uint32_t>(uripp::max_length));
}

TEST(detail_offset_table, to_offset_fails_with_the_error_the_caller_chooses) {
    using uripp::detail::to_offset;
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(error_of(to_offset(uripp::max_length + 1, error::input_too_long)), error::input_too_long);
    EXPECT_EQ(error_of(to_offset(largest, error::input_too_long)), error::input_too_long);
    EXPECT_EQ(error_of(to_offset(uripp::max_length + 1, error::result_too_long)), error::result_too_long);
    EXPECT_EQ(error_of(to_offset(largest, error::result_too_long)), error::result_too_long);
}

} // namespace
