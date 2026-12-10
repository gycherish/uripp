#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::charset;
using uripp::error;
using uripp_test::all_bytes;
using uripp_test::error_of;
using uripp_test::percent_encoded;
using namespace std::string_view_literals;

TEST(detail_percent, is_percent_encoding_needs_two_hexadecimal_digits_after_the_percent) {
    using uripp::detail::is_percent_encoding;
    EXPECT_TRUE(is_percent_encoding("%41", 0));
    EXPECT_TRUE(is_percent_encoding("a%fF", 1));
    EXPECT_TRUE(is_percent_encoding("%%41", 1));
    EXPECT_FALSE(is_percent_encoding("%4", 0));
    EXPECT_FALSE(is_percent_encoding("%", 0));
    EXPECT_FALSE(is_percent_encoding("%g1", 0));
    EXPECT_FALSE(is_percent_encoding("%1g", 0));
    EXPECT_FALSE(is_percent_encoding("%%41", 0));
    // Only the bytes of the view count, not those after it.
    EXPECT_FALSE(is_percent_encoding("a%41"sv.substr(0, 3), 1));
}

TEST(detail_percent, percent_value_of_every_byte_in_either_case) {
    for (const char c : all_bytes()) {
        EXPECT_EQ(uripp::detail::percent_value(percent_encoded(c, true), 0), c);
        EXPECT_EQ(uripp::detail::percent_value("x" + percent_encoded(c, false), 1), c);
    }
}

TEST(detail_percent, encoding_of_follows_the_rules_in_order) {
    using uripp::detail::byte_encoding;
    using uripp::detail::encoding_of;
    EXPECT_EQ(encoding_of(' ', charset{" "}, true), byte_encoding::plus);
    EXPECT_EQ(encoding_of(' ', charset{" "}, false), byte_encoding::literal);
    EXPECT_EQ(encoding_of('+', charset{"+"}, true), byte_encoding::percent);
    EXPECT_EQ(encoding_of('+', charset{"+"}, false), byte_encoding::literal);
    EXPECT_EQ(encoding_of('%', charset{"%"}, false), byte_encoding::percent);
    EXPECT_EQ(encoding_of('a', charset{"a"}, true), byte_encoding::literal);
    EXPECT_EQ(encoding_of('a', charset{}, false), byte_encoding::percent);
}

TEST(detail_percent, encoded_length_counts_one_or_three_per_byte) {
    using uripp::detail::encoded_length;
    EXPECT_EQ(encoded_length("", uripp::unreserved_chars, false), 0U);
    EXPECT_EQ(encoded_length("abc", uripp::unreserved_chars, false), 3U);
    EXPECT_EQ(encoded_length("a b", uripp::unreserved_chars, false), 5U);
    EXPECT_EQ(encoded_length("a b", uripp::unreserved_chars, true), 3U);
    EXPECT_EQ(encoded_length("a+b", uripp::query_chars, true), 5U);
    EXPECT_EQ(encoded_length("   ", uripp::unreserved_chars, false), 9U);
    EXPECT_EQ(encoded_length(all_bytes(), charset{}, false), 768U);
    for (const std::string_view bytes : {"a b/%41"sv, "a b+c"sv, "\xC3\xA9"sv, "%%"sv}) {
        EXPECT_EQ(encoded_length(bytes, uripp::param_chars, true),
            uripp::encode(bytes, uripp::param_chars, {.space_as_plus = true}).size())
            << bytes;
    }
}

TEST(detail_percent, skip_allowed_stops_at_the_first_byte_it_cannot_skip) {
    using uripp::detail::skip_allowed;
    EXPECT_EQ(skip_allowed("abc/def", 0, uripp::segment_chars), 3U);
    EXPECT_EQ(skip_allowed("abc/def", 4, uripp::segment_chars), 7U);
    EXPECT_EQ(skip_allowed("abc", 3, uripp::segment_chars), 3U);
    EXPECT_EQ(skip_allowed("", 0, uripp::segment_chars), 0U);
    EXPECT_EQ(skip_allowed("%41%42x", 0, charset{}), 6U);
    EXPECT_EQ(skip_allowed("a b%zz", 0, uripp::segment_chars), 1U);
}

TEST(detail_percent, skip_allowed_reports_an_invalid_percent) {
    using uripp::detail::skip_allowed;
    EXPECT_EQ(error_of(skip_allowed("ab%zz", 1, uripp::segment_chars)), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(skip_allowed("ab%4", 0, uripp::segment_chars)), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(skip_allowed("%", 0, charset{"%"})), error::invalid_percent_encoding);
}

TEST(detail_percent, decode_at_decodes_one_byte) {
    using uripp::detail::decode_at;
    const auto plain = decode_at("ab", 1, false);
    EXPECT_EQ(plain.value, 'b');
    EXPECT_EQ(plain.next, 2U);
    EXPECT_FALSE(plain.from_percent);

    const auto encoded = decode_at("x%2fy", 1, false);
    EXPECT_EQ(encoded.value, '/');
    EXPECT_EQ(encoded.next, 4U);
    EXPECT_TRUE(encoded.from_percent);

    const auto high = decode_at("%FF", 0, false);
    EXPECT_EQ(high.value, '\xFF');
    EXPECT_TRUE(high.from_percent);
}

TEST(detail_percent, decode_at_handles_plus) {
    using uripp::detail::decode_at;
    EXPECT_EQ(decode_at("+", 0, true).value, ' ');
    EXPECT_FALSE(decode_at("+", 0, true).from_percent);
    EXPECT_EQ(decode_at("+", 0, false).value, '+');
    EXPECT_EQ(decode_at("%2B", 0, true).value, '+');
    EXPECT_TRUE(decode_at("%2B", 0, true).from_percent);
}

TEST(detail_percent, decode_at_returns_an_invalid_percent_as_itself_without_reading_past_the_text) {
    using uripp::detail::decode_at;
    for (const std::string_view text : {"%"sv, "%4"sv, "%zz"sv, "%4z"sv}) {
        const auto decoded = decode_at(text, 0, false);
        EXPECT_EQ(decoded.value, '%') << text;
        EXPECT_EQ(decoded.next, 1U) << text;
        EXPECT_FALSE(decoded.from_percent) << text;
    }
    // The text ends inside a would-be "%XX": only the bytes of the view are read.
    constexpr std::string_view buffer = "a%41";
    const auto truncated = decode_at(buffer.substr(0, 3), 1, false);
    EXPECT_EQ(truncated.value, '%');
    EXPECT_EQ(truncated.next, 2U);
}

TEST(detail_percent, decoded_host_forbids_controls_space_del_and_delimiters) {
    const std::string forbidden = uripp_test::forbidden_in_decoded_host();
    for (const char c : all_bytes()) {
        EXPECT_EQ(uripp::detail::is_forbidden_in_decoded_host(c), forbidden.contains(c))
            << static_cast<int>(static_cast<unsigned char>(c));
    }
}

TEST(detail_percent, decode_valid_decodes_validated_text) {
    using uripp::detail::decode_valid;
    EXPECT_EQ(decode_valid("", false), "");
    EXPECT_EQ(decode_valid("a%2Fb+c", false), "a/b+c");
    EXPECT_EQ(decode_valid("a%2Fb+c", true), "a/b c");
    EXPECT_EQ(decode_valid("%2541", false), "%41");
    EXPECT_EQ(decode_valid("%00%ff", false), "\0\xFF"sv);
    EXPECT_EQ(decode_valid("%zz%4", false), "%zz%4");
}

TEST(detail_percent, decoded_equals_compares_the_decoded_form) {
    using uripp::detail::decoded_equals;
    EXPECT_TRUE(decoded_equals("", "", false, false));
    EXPECT_TRUE(decoded_equals("a%41", "aA", false, false));
    EXPECT_FALSE(decoded_equals("a%41", "aa", false, false));
    EXPECT_TRUE(decoded_equals("a%41", "aa", false, true));
    EXPECT_FALSE(decoded_equals("ab", "a", false, false));
    EXPECT_FALSE(decoded_equals("a", "ab", false, false));
    EXPECT_FALSE(decoded_equals("", "a", false, false));
    EXPECT_TRUE(decoded_equals("a+b", "a+b", false, false));
    EXPECT_FALSE(decoded_equals("a+b", "a b", false, false));
    EXPECT_TRUE(decoded_equals("a+b", "a b", true, false));
    EXPECT_TRUE(decoded_equals("%2B", "+", true, false));
    EXPECT_TRUE(decoded_equals("%00", "\0"sv, false, false));
    EXPECT_FALSE(decoded_equals("\xC0", "\xE0", false, true));
}

TEST(detail_percent, decoded_texts_equal_compares_two_decoded_forms) {
    using uripp::detail::decoded_texts_equal;
    EXPECT_TRUE(decoded_texts_equal("", "", false, false));
    EXPECT_TRUE(decoded_texts_equal("a%62", "%61b", false, false));
    EXPECT_FALSE(decoded_texts_equal("a%62", "a", false, false));
    EXPECT_FALSE(decoded_texts_equal("a", "a%62", false, false));
    EXPECT_FALSE(decoded_texts_equal("a%42", "ab", false, false));
    EXPECT_TRUE(decoded_texts_equal("a%42", "Ab", false, true));
    EXPECT_FALSE(decoded_texts_equal("a+b", "a%20b", false, false));
    EXPECT_TRUE(decoded_texts_equal("a+b", "a%20b", true, false));
    EXPECT_TRUE(decoded_texts_equal("%2B", "+", false, false));
    EXPECT_FALSE(decoded_texts_equal("%2B", "+", true, false));
}

TEST(detail_percent, decoded_texts_equal_agrees_with_decoded_equals) {
    using uripp::detail::decode_valid;
    using uripp::detail::decoded_equals;
    using uripp::detail::decoded_texts_equal;
    const std::vector<std::string_view> texts{"", "a", "A", "a%41", "%61", "a+b", "a%20b", "a b", "%2B", "+", "%2b%41"};
    for (const bool plus : {false, true}) {
        for (const bool ignore_case : {false, true}) {
            for (const std::string_view a : texts) {
                for (const std::string_view b : texts) {
                    EXPECT_EQ(decoded_texts_equal(a, b, plus, ignore_case),
                        decoded_equals(a, decode_valid(b, plus), plus, ignore_case))
                        << a << " " << b << " " << plus << ignore_case;
                }
            }
        }
    }
}

TEST(detail_percent, encode_into_writes_what_encode_returns) {
    using uripp::detail::encode_into;
    using uripp::detail::encoded_length;
    const std::string bytes = all_bytes();
    for (const charset& allowed : {uripp::unreserved_chars, uripp::query_chars, charset{}}) {
        for (const bool plus : {false, true}) {
            std::string out(encoded_length(bytes, allowed, plus), '?');
            const char* const end = encode_into(out.data(), bytes, allowed, plus);
            EXPECT_EQ(end, out.data() + out.size());
            EXPECT_EQ(out, uripp::encode(bytes, allowed, {.space_as_plus = plus}));
        }
    }
    std::string out = "xy";
    EXPECT_EQ(encode_into(out.data(), "", uripp::unreserved_chars, false), out.data());
    EXPECT_EQ(out, "xy");
}

TEST(detail_percent, append_percent_normalized_decodes_unreserved_and_uppercases_hex) {
    using uripp::detail::append_percent_normalized;
    std::string out = "x";
    append_percent_normalized(out, "y%41%7e%2f%c3%a9", true, true);
    EXPECT_EQ(out, "xyA~%2F%C3%A9");

    out.clear();
    append_percent_normalized(out, "%41%2f", true, false);
    EXPECT_EQ(out, "A%2f");

    out.clear();
    append_percent_normalized(out, "%41%2f", false, true);
    EXPECT_EQ(out, "%41%2F");

    out.clear();
    append_percent_normalized(out, "%41%2f", false, false);
    EXPECT_EQ(out, "%41%2f");
}

TEST(detail_percent, append_percent_normalized_decodes_every_unreserved_byte_and_nothing_else) {
    using uripp::detail::append_percent_normalized;
    for (const char c : all_bytes()) {
        std::string out;
        append_percent_normalized(out, percent_encoded(c, false), true, true);
        EXPECT_EQ(out, uripp::unreserved_chars.contains(c) ? std::string(1, c) : percent_encoded(c, true));
    }
}

TEST(detail_percent, append_percent_normalized_copies_other_bytes) {
    using uripp::detail::append_percent_normalized;
    std::string out;
    append_percent_normalized(out, "a/b?c=d&e", true, true);
    EXPECT_EQ(out, "a/b?c=d&e");
    out.clear();
    append_percent_normalized(out, "%zz%4", true, true);
    EXPECT_EQ(out, "%zz%4");
    out.clear();
    append_percent_normalized(out, "", true, true);
    EXPECT_EQ(out, "");
}

} // namespace
