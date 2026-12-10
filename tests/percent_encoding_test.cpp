#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

using uripp::charset;
using uripp::decode;
using uripp::encode;
using uripp::error;
using uripp::validate;
using uripp_test::all_bytes;
using uripp_test::error_of;
using uripp_test::unreserved;
using namespace std::string_view_literals;

TEST(percent_encoding, encode_never_fails_and_returns_a_string) {
    static_assert(std::is_same_v<decltype(encode("", uripp::path_chars)), std::string>);
    static_assert(std::is_same_v<decltype(encode("", uripp::path_chars, {.space_as_plus = true})), std::string>);
    SUCCEED();
}

TEST(percent_encoding, encode_examples_of_the_design) {
    EXPECT_EQ(encode("a b/%41", uripp::path_chars), "a%20b/%2541");
    EXPECT_EQ(encode("a b+c", uripp::param_chars, {.space_as_plus = true}), "a+b%2Bc");
    EXPECT_EQ(encode("\xC3\xA9", uripp::unreserved_chars), "%C3%A9");
}

TEST(percent_encoding, encode_writes_every_byte_outside_the_set_as_uppercase_hex) {
    std::string expected;
    for (const char c : all_bytes()) {
        const auto b = static_cast<unsigned int>(static_cast<unsigned char>(c));
        expected += '%';
        expected += "0123456789ABCDEF"[b / 16];
        expected += "0123456789ABCDEF"[b % 16];
    }
    EXPECT_EQ(encode(all_bytes(), charset{}), expected);
    EXPECT_EQ(encode("\0"sv, uripp::unreserved_chars), "%00");
    EXPECT_EQ(encode("\xAB\xff", uripp::unreserved_chars), "%AB%FF");
}

TEST(percent_encoding, encode_keeps_the_bytes_in_the_set) {
    EXPECT_EQ(encode("", uripp::unreserved_chars), "");
    EXPECT_EQ(encode(unreserved(), uripp::unreserved_chars), unreserved());
    EXPECT_EQ(encode("a/b?c", uripp::segment_chars), "a%2Fb%3Fc");
    EXPECT_EQ(encode("a/b?c", uripp::query_chars), "a/b?c");
    EXPECT_EQ(encode("a+b c", uripp::query_chars), "a+b%20c");
    EXPECT_EQ(encode("a+b c", uripp::param_chars), "a%2Bb%20c");
}

TEST(percent_encoding, encode_does_not_recognize_existing_percent_encoding) {
    EXPECT_EQ(encode("%41", uripp::path_chars), "%2541");
    EXPECT_EQ(encode("%", uripp::path_chars), "%25");
}

TEST(percent_encoding, encode_always_encodes_percent_even_when_the_set_has_it) {
    EXPECT_EQ(encode("%", charset{"%"}), "%25");
    EXPECT_EQ(encode("a%b", charset{"%ab"}), "a%25b");
}

TEST(percent_encoding, space_as_plus_writes_plus_itself_as_percent_2b) {
    EXPECT_EQ(encode("a+b c", uripp::query_chars, {.space_as_plus = true}), "a%2Bb+c");
    EXPECT_EQ(encode("+ +", charset{"+"}, {.space_as_plus = true}), "%2B+%2B");
    EXPECT_EQ(encode(" ", charset{" "}, {.space_as_plus = true}), "+");
    EXPECT_EQ(encode(" ", charset{" "}), " ");
    EXPECT_EQ(encode("% ", charset{}, {.space_as_plus = true}), "%25+");
}

TEST(percent_encoding, encode_then_decode_gives_the_bytes_back) {
    const std::vector<charset> sets{uripp::unreserved_chars, uripp::pchars, uripp::path_chars, uripp::query_chars,
        uripp::param_chars, uripp::fragment_chars, charset{all_bytes()}, charset{}};
    for (const charset& set : sets) {
        EXPECT_EQ(decode(encode(all_bytes(), set)), all_bytes());
        EXPECT_EQ(decode(encode(all_bytes(), set, {.space_as_plus = true}), {.plus_as_space = true}), all_bytes());
    }
}

TEST(percent_encoding, decode_examples_of_the_design) {
    EXPECT_EQ(decode("a%2Fb+c"), "a/b+c");
    EXPECT_EQ(decode("a%2Fb+c", {.plus_as_space = true}), "a/b c");
    EXPECT_EQ(decode("%2541"), "%41");
    EXPECT_EQ(error_of(decode("a%2")), error::invalid_percent_encoding);
}

TEST(percent_encoding, decode_accepts_hex_digits_of_either_case) {
    EXPECT_EQ(decode("%2f%2F%aB%Ab"), "//\xAB\xAB");
    EXPECT_EQ(decode("%00"), "\0"sv);
    std::string every;
    for (const char c : all_bytes()) {
        const auto b = static_cast<unsigned int>(static_cast<unsigned char>(c));
        every += '%';
        every += "0123456789abcdef"[b / 16];
        every += "0123456789abcdef"[b % 16];
    }
    EXPECT_EQ(decode(every), all_bytes());
}

TEST(percent_encoding, decode_keeps_other_bytes) {
    EXPECT_EQ(decode(""), "");
    EXPECT_EQ(decode("a b\xFF#?"), "a b\xFF#?");
    EXPECT_EQ(decode("%2B", {.plus_as_space = true}), "+");
    EXPECT_EQ(decode("++", {.plus_as_space = true}), "  ");
}

TEST(percent_encoding, decode_fails_on_an_invalid_percent) {
    EXPECT_EQ(error_of(decode("%")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decode("abc%")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decode("%g1")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decode("%1g")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decode("%41%zz%")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decode("%%41")), error::invalid_percent_encoding);
}

TEST(percent_encoding, validate_examples_of_the_design) {
    EXPECT_EQ(error_of(validate("a%2Fb?", uripp::path_chars)), error::invalid_character);
    EXPECT_TRUE(validate("a%2Fb", uripp::path_chars));
}

TEST(percent_encoding, validate_accepts_set_bytes_and_valid_percent_encoding) {
    EXPECT_TRUE(validate("", uripp::path_chars));
    EXPECT_TRUE(validate("", charset{}));
    EXPECT_TRUE(validate("%25%7e%7E", charset{}));
    EXPECT_TRUE(validate(unreserved(), uripp::unreserved_chars));
}

TEST(percent_encoding, validate_reports_the_first_error_from_the_left) {
    EXPECT_EQ(error_of(validate("%zz ", uripp::path_chars)), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(validate(" %zz", uripp::path_chars)), error::invalid_character);
    EXPECT_EQ(error_of(validate("ab%4", uripp::path_chars)), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(validate("ab\xC3", uripp::path_chars)), error::invalid_character);
    EXPECT_EQ(error_of(validate("a#b", uripp::query_chars)), error::invalid_character);
}

TEST(percent_encoding, validate_treats_percent_as_an_encoding_even_when_the_set_has_it) {
    EXPECT_EQ(error_of(validate("%", charset{"%"})), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(validate("a%z", charset{"%az"})), error::invalid_percent_encoding);
}

} // namespace
