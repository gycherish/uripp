#include "test_support.hpp"
#include "uripp/detail/ascii.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using uripp_test::all_bytes;

// Finds the character in a constexpr constructor, as the segment iterators do.
struct slash_at {
    std::size_t index;

    constexpr slash_at(std::string_view text, std::size_t pos) : index{uripp::detail::find_char(text, '/', pos)} {}
};

TEST(detail_ascii, case_conversion_changes_only_ascii_letters) {
    for (const char c : all_bytes()) {
        const bool upper = c >= 'A' && c <= 'Z';
        const bool lower = c >= 'a' && c <= 'z';
        EXPECT_EQ(uripp::detail::ascii_to_lower(c), upper ? static_cast<char>(c + 32) : c);
        EXPECT_EQ(uripp::detail::ascii_to_upper(c), lower ? static_cast<char>(c - 32) : c);
    }
}

TEST(detail_ascii, ascii_iequals_ignores_only_ascii_letter_case) {
    using uripp::detail::ascii_iequals;
    EXPECT_TRUE(ascii_iequals("", ""));
    EXPECT_TRUE(ascii_iequals("HTTP", "http"));
    EXPECT_TRUE(ascii_iequals("Http+Ws", "hTTP+wS"));
    EXPECT_FALSE(ascii_iequals("http", "https"));
    EXPECT_FALSE(ascii_iequals("a", ""));
    EXPECT_FALSE(ascii_iequals("@", "`"));
    EXPECT_FALSE(ascii_iequals("[", "{"));
    EXPECT_FALSE(ascii_iequals("\xC0", "\xE0"));
}

TEST(detail_ascii, find_char_matches_string_view_find) {
    // Not a constant, so the compiler does not fold the find of std::string_view.
    const std::string text = "/a//b/";
    for (const char c : {'/', 'a', 'b', 'x'}) {
        for (std::size_t pos = 0; pos <= text.size() + 1; ++pos) {
            EXPECT_EQ(uripp::detail::find_char(text, c, pos), std::string_view{text}.find(c, pos)) << c << ' ' << pos;
        }
    }
    EXPECT_EQ(uripp::detail::find_char("", '/'), std::string_view::npos);
    EXPECT_EQ(uripp::detail::find_char("a/b", '/'), 1U);
}

TEST(detail_ascii, find_char_in_text_at_an_offset_into_a_constant) {
    // GCC 15 and 16 in C++26 mode fold the find of std::string_view in this initializer to 11.
    static constexpr std::string_view text = "http://h/a/b";
    auto slash = slash_at{text.substr(8), 1};
    EXPECT_EQ(slash.index, 2U);
}

TEST(detail_ascii, hex_value_of_every_byte) {
    for (const char c : all_bytes()) {
        int expected = -1;
        if (c >= '0' && c <= '9') {
            expected = c - '0';
        } else if (c >= 'A' && c <= 'F') {
            expected = c - 'A' + 10;
        } else if (c >= 'a' && c <= 'f') {
            expected = c - 'a' + 10;
        }
        EXPECT_EQ(uripp::detail::hex_value(c), expected) << static_cast<int>(static_cast<unsigned char>(c));
    }
}

TEST(detail_ascii, hex_digits_of_every_value) {
    for (unsigned int v = 0; v < 16; ++v) {
        EXPECT_EQ(uripp::detail::hex_upper(v), "0123456789ABCDEF"[v]);
        EXPECT_EQ(uripp::detail::hex_lower(v), "0123456789abcdef"[v]);
    }
}

TEST(detail_ascii, hex_digits_take_only_the_low_four_bits) {
    EXPECT_EQ(uripp::detail::hex_upper(0x1AU), 'A');
    EXPECT_EQ(uripp::detail::hex_lower(0xFFFFFFF0U), '0');
}

} // namespace
