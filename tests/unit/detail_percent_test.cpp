#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::charset;
using uripp::error;
using uripp_test::all_bytes;
using uripp_test::error_of;
using uripp_test::percent_encoded;
using uripp_test::percent_texts;
using namespace std::string_view_literals;

auto measured(std::string_view text) -> std::pair<std::size_t, bool> {
    const uripp::detail::decoded_measure measure = uripp::detail::measure_decoded(text);
    return {measure.length, measure.valid};
}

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

TEST(detail_percent, saturating_encoded_length_adds_two_per_percent_up_to_the_largest_size) {
    using uripp::detail::saturating_encoded_length;
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(saturating_encoded_length(0, 0), 0U);
    EXPECT_EQ(saturating_encoded_length(5, 2), 9U);
    EXPECT_EQ(saturating_encoded_length(largest, 0), largest);
    EXPECT_EQ(saturating_encoded_length(largest - 3, 1), largest - 1);
    EXPECT_EQ(saturating_encoded_length(largest - 2, 1), largest);
    const std::size_t third = largest / 3;
    EXPECT_EQ(saturating_encoded_length(third, third), 3 * third);
    // Wrapping around would give 0 and 2.
    EXPECT_EQ(saturating_encoded_length(largest - 1, 1), largest);
    EXPECT_EQ(saturating_encoded_length(third + 1, third + 1), largest);
    EXPECT_EQ(saturating_encoded_length(largest, largest), largest);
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

TEST(detail_percent, is_invalid_percent_holds_only_for_a_percent_without_two_hexadecimal_digits) {
    using uripp::detail::decode_at;
    using uripp::detail::is_invalid_percent;
    for (const bool plus : {false, true}) {
        EXPECT_TRUE(is_invalid_percent(decode_at("%", 0, plus)));
        EXPECT_TRUE(is_invalid_percent(decode_at("%4g", 0, plus)));
        EXPECT_TRUE(is_invalid_percent(decode_at("%%41", 0, plus)));
        EXPECT_FALSE(is_invalid_percent(decode_at("%25", 0, plus)));
        EXPECT_FALSE(is_invalid_percent(decode_at("%%41", 1, plus)));
        EXPECT_FALSE(is_invalid_percent(decode_at("+", 0, plus)));
        EXPECT_FALSE(is_invalid_percent(decode_at("a", 0, plus)));
    }
}

TEST(detail_percent, measure_decoded_counts_one_byte_per_step) {
    EXPECT_EQ(measured(""), std::pair(0UZ, true));
    EXPECT_EQ(measured("abc"), std::pair(3UZ, true));
    EXPECT_EQ(measured("a%20b"), std::pair(3UZ, true));
    EXPECT_EQ(measured("%2541"), std::pair(3UZ, true));
    EXPECT_EQ(measured("a+b"), std::pair(3UZ, true));
    EXPECT_EQ(measured("%00%ff"), std::pair(2UZ, true));
}

TEST(detail_percent, measure_decoded_walks_past_an_invalid_percent) {
    EXPECT_EQ(measured("%"), std::pair(1UZ, false));
    EXPECT_EQ(measured("a%2"), std::pair(3UZ, false));
    EXPECT_EQ(measured("%zz%41"), std::pair(4UZ, false));
    EXPECT_EQ(measured("%%41"), std::pair(2UZ, false));
    EXPECT_EQ(measured("%41%"), std::pair(2UZ, false));
}

TEST(detail_percent, measure_decoded_agrees_with_a_count_by_rfc_3986) {
    // decode is built on measure_decoded, so the expectation is counted here without the library: a '%' followed by
    // two hexadecimal digits makes one byte of three (RFC 3986 section 2.1), any other byte one of itself.
    const auto is_hex = [](char c) -> bool { return "0123456789abcdefABCDEF"sv.contains(c); };
    for (const std::string& text : percent_texts()) {
        std::size_t length = 0;
        bool valid = true;
        for (std::size_t i = 0; i < text.size(); ++length) {
            if (text[i] != '%') {
                ++i;
            } else if (i + 2 < text.size() && is_hex(text[i + 1]) && is_hex(text[i + 2])) {
                i += 3;
            } else {
                valid = false;
                ++i;
            }
        }
        EXPECT_EQ(measured(text), std::pair(length, valid)) << text;
    }
}

TEST(detail_percent, decode_into_writes_the_measured_length_for_any_text) {
    using uripp::detail::decode_into;
    for (const std::string& text : percent_texts()) {
        for (const bool plus : {false, true}) {
            const std::size_t length = measured(text).first;
            std::string out(length + 2, '?');
            const char* const end = decode_into(out.data(), text, plus);
            EXPECT_EQ(end, out.data() + length) << text;
            EXPECT_EQ(out.substr(length), "??") << text;
            const uripp::result<std::string> decoded = uripp::decode(text, {.plus_as_space = plus});
            if (decoded) {
                EXPECT_EQ(out.substr(0, length), *decoded) << text;
            }
        }
    }
}

TEST(detail_percent, decode_into_writes_an_invalid_percent_as_itself) {
    using uripp::detail::decode_into;
    std::array<char, 6> out{};
    EXPECT_EQ(decode_into(out.data(), "a%2%41", false), out.data() + 4);
    EXPECT_EQ(std::string_view(out.data(), 4), "a%2A");
    EXPECT_EQ(decode_into(out.data(), "%zz+", true), out.data() + 4);
    EXPECT_EQ(std::string_view(out.data(), 4), "%zz ");
    EXPECT_EQ(decode_into(out.data(), "", true), out.data());
}

TEST(detail_percent, decode_into_decodes_in_place) {
    using uripp::detail::decode_into;
    for (const std::string& text : percent_texts()) {
        for (const bool plus : {false, true}) {
            const std::size_t length = measured(text).first;
            std::string separate(length, '?');
            decode_into(separate.data(), text, plus);
            std::string buffer = text;
            const char* const end = decode_into(buffer.data(), buffer, plus);
            EXPECT_EQ(end, buffer.data() + length) << text;
            EXPECT_EQ(buffer.substr(0, length), separate) << text;
            EXPECT_EQ(buffer.substr(length), text.substr(length)) << text;
        }
    }
}

TEST(detail_percent, buffer_overlaps_when_a_byte_is_shared) {
    using uripp::detail::buffer_overlaps;
    std::array<char, 8> bytes{};
    const std::span<const char> buffer{bytes};
    const std::string_view text{bytes.data(), bytes.size()};
    EXPECT_TRUE(buffer_overlaps(buffer, text));
    EXPECT_TRUE(buffer_overlaps(buffer.first(4), text.substr(3, 2)));
    EXPECT_TRUE(buffer_overlaps(buffer.subspan(4), text.substr(0, 5)));
    EXPECT_FALSE(buffer_overlaps(buffer.first(4), text.substr(4)));
    EXPECT_FALSE(buffer_overlaps(buffer.subspan(4), text.substr(0, 4)));
    EXPECT_FALSE(buffer_overlaps(buffer.first(0), text));
    EXPECT_FALSE(buffer_overlaps(buffer, text.substr(2, 0)));
    EXPECT_FALSE(buffer_overlaps(std::span<const char>{}, std::string_view{}));
    const std::string other = "abc";
    EXPECT_FALSE(buffer_overlaps(buffer, other));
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

TEST(detail_percent, decoded_equals_is_false_when_the_text_has_an_invalid_percent) {
    using uripp::detail::decoded_equals;
    for (const std::string_view text : {"%"sv, "%zz"sv, "a%"sv, "%4"sv, "%4g"sv, "%%41"sv, "%41%"sv}) {
        for (const bool plus : {false, true}) {
            for (const bool ignore_case : {false, true}) {
                EXPECT_FALSE(decoded_equals(text, text, plus, ignore_case)) << text;
            }
        }
    }
    EXPECT_FALSE(decoded_equals("%%41", "%A", false, false));
    EXPECT_FALSE(decoded_equals("%41%", "A%", false, false));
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

/// The bytes that for_each_percent_normalized gives, and after each one '1' when it belongs to a kept "%XX", else '0'.
/// It gives no more bytes than `text` has, so twice that is room enough.
auto percent_normalized(std::string_view text, bool decode_unreserved, bool uppercase_hex) -> std::string {
    std::string out(2 * text.size(), '\0');
    std::size_t length = 0;
    uripp::detail::for_each_percent_normalized(
        text, decode_unreserved, uppercase_hex, [&out, &length](char c, bool encoded) noexcept -> void {
            out[length++] = c;
            out[length++] = encoded ? '1' : '0';
        });
    out.resize(length);
    return out;
}

/// The bytes alone.
auto percent_normalized_bytes(std::string_view text, bool decode_unreserved, bool uppercase_hex) -> std::string {
    std::string out(text.size(), '\0');
    std::size_t length = 0;
    uripp::detail::for_each_percent_normalized(text, decode_unreserved, uppercase_hex,
        [&out, &length](char c, bool /*encoded*/) noexcept -> void { out[length++] = c; });
    out.resize(length);
    return out;
}

TEST(detail_percent, for_each_percent_normalized_decodes_unreserved_and_uppercases_hex) {
    EXPECT_EQ(percent_normalized_bytes("y%41%7e%2f%c3%a9", true, true), "yA~%2F%C3%A9");
    EXPECT_EQ(percent_normalized_bytes("%41%2f", true, false), "A%2f");
    EXPECT_EQ(percent_normalized_bytes("%41%2f", false, true), "%41%2F");
    EXPECT_EQ(percent_normalized_bytes("%41%2f", false, false), "%41%2f");
}

TEST(detail_percent, for_each_percent_normalized_marks_the_bytes_of_kept_percent_encodings) {
    EXPECT_EQ(percent_normalized("a%41%2f", true, true), "a0A0%121F1");
    EXPECT_EQ(percent_normalized("%41", false, false), "%14111");
    EXPECT_EQ(percent_normalized("%zz%4", true, true), "%0z0z0%040");
}

TEST(detail_percent, for_each_percent_normalized_decodes_every_unreserved_byte_and_nothing_else) {
    for (const char c : all_bytes()) {
        EXPECT_EQ(percent_normalized_bytes(percent_encoded(c, false), true, true),
            uripp::unreserved_chars.contains(c) ? std::string(1, c) : percent_encoded(c, true));
    }
}

TEST(detail_percent, for_each_percent_normalized_gives_other_bytes_as_they_are) {
    EXPECT_EQ(percent_normalized_bytes("a/b?c=d&e", true, true), "a/b?c=d&e");
    EXPECT_EQ(percent_normalized_bytes("%zz%4", true, true), "%zz%4");
    EXPECT_EQ(percent_normalized_bytes("", true, true), "");
}

TEST(detail_percent, for_each_percent_normalized_runs_in_constant_evaluation) {
    constexpr auto count = []() -> std::size_t {
        std::size_t n = 0;
        uripp::detail::for_each_percent_normalized(
            "%7e%2f", true, true, [&n](char /*c*/, bool /*encoded*/) noexcept -> void { ++n; });
        return n;
    }();
    static_assert(count == 4);
    EXPECT_EQ(count, 4U);
}

} // namespace
