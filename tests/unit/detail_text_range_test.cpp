#include "test_support.hpp"
#include "uripp/detail/text_range.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace {

using uripp::detail::text_range;

TEST(detail_text_range, slice_gives_the_bytes_of_the_range) {
    constexpr std::string_view text = "abcdef";
    EXPECT_EQ(uripp::detail::slice(text, text_range{.begin = 1, .end = 4}), "bcd");
    EXPECT_EQ(uripp::detail::slice(text, text_range{.begin = 0, .end = 6}), text);
    const std::string_view empty = uripp::detail::slice(text, text_range{.begin = 6, .end = 6});
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.data(), text.data() + 6);
}

TEST(detail_text_range, starts_in_takes_the_start_of_the_part_only) {
    using uripp::detail::starts_in;
    const std::string text = "abcdef";
    const std::string other = "abcdef";
    const std::string_view whole{text};
    EXPECT_TRUE(starts_in(whole.substr(0, 2), whole));
    EXPECT_TRUE(starts_in(whole.substr(5), whole));
    EXPECT_TRUE(starts_in(whole.substr(2, 0), whole));
    EXPECT_TRUE(starts_in(whole.substr(3), whole.substr(0, 4)));
    EXPECT_FALSE(starts_in(whole.substr(6), whole));
    EXPECT_FALSE(starts_in(whole, whole.substr(1)));
    EXPECT_FALSE(starts_in(other, whole));
    EXPECT_FALSE(starts_in(whole, std::string_view{}));
}

TEST(detail_text_range, overlaps_needs_a_shared_byte) {
    using uripp::detail::overlaps;
    const std::string text = "abcdef";
    const std::string other = "abcdef";
    const std::string_view whole{text};
    EXPECT_TRUE(overlaps(whole.substr(1, 2), whole));
    EXPECT_TRUE(overlaps(whole, whole.substr(5)));
    EXPECT_TRUE(overlaps(whole.substr(0, 4), whole.substr(3)));
    EXPECT_FALSE(overlaps(whole.substr(0, 3), whole.substr(3)));
    EXPECT_FALSE(overlaps(whole.substr(2, 0), whole));
    EXPECT_FALSE(overlaps(whole, whole.substr(6)));
    EXPECT_FALSE(overlaps(other, whole));
}

TEST(detail_text_range, offset_in_is_where_the_part_starts) {
    using uripp::detail::offset_in;
    const std::string text = "abcdef";
    const std::string_view whole{text};
    EXPECT_EQ(offset_in(whole, whole), 0U);
    EXPECT_EQ(offset_in(whole, whole.substr(2, 3)), 2U);
    EXPECT_EQ(offset_in(whole, whole.substr(6)), 6U);
}

} // namespace
