#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::charset;
using uripp::decode;
using uripp::decoded_equals;
using uripp::decoded_iequals;
using uripp::decoded_size;
using uripp::encode;
using uripp::encoded_size;
using uripp::error;
using uripp::validate;
using uripp_test::all_bytes;
using uripp_test::all_texts;
using uripp_test::allocations_since;
using uripp_test::error_of;
using uripp_test::percent_encoded;
using uripp_test::percent_texts;
using uripp_test::text_of;
using uripp_test::unreserved;
using namespace std::string_view_literals;

using char_array = char[4]; // NOLINT(modernize-avoid-c-arrays): callers pass character arrays as buffers

template <class Buffer> constexpr bool decodes_into = requires(Buffer& out) { uripp::decode(out, std::string_view{}); };

template <class Buffer>
constexpr bool encodes_into = requires(Buffer& out) { uripp::encode(out, std::string_view{}, uripp::path_chars); };

static_assert(decodes_into<std::array<char, 4>> && decodes_into<std::string> && decodes_into<std::vector<char>>);
static_assert(decodes_into<char_array> && decodes_into<std::span<char>>);
static_assert(!decodes_into<const std::string> && !decodes_into<const std::array<char, 4>>);
static_assert(!decodes_into<const char_array>);
static_assert(encodes_into<std::array<char, 4>> && encodes_into<std::string> && encodes_into<char_array>);
static_assert(!encodes_into<const std::string> && !encodes_into<const char_array>);

template <class Buffer>
constexpr bool decodes_into_pointer_and_length =
    requires(Buffer& out) { uripp::decode(out.data(), out.size(), std::string_view{}); };

template <class Buffer>
constexpr bool encodes_into_pointer_and_length =
    requires(Buffer& out) { uripp::encode(out.data(), out.size(), std::string_view{}, uripp::path_chars); };

// The pointer and length form of other libraries does not compile, rather than quietly meaning something else.
static_assert(!decodes_into_pointer_and_length<std::array<char, 4>>);
static_assert(!encodes_into_pointer_and_length<std::array<char, 4>>);

TEST(percent_encoding, encode_never_fails_and_returns_a_string) {
    static_assert(std::is_same_v<decltype(encode("", uripp::path_chars)), std::string>);
    static_assert(std::is_same_v<decltype(encode("", uripp::path_chars, {.space_as_plus = true})), std::string>);
    SUCCEED();
}

TEST(percent_encoding, encode_examples) {
    EXPECT_EQ(encode("a b/%41", uripp::path_chars), "a%20b/%2541");
    EXPECT_EQ(encode("a b+c", uripp::param_chars, {.space_as_plus = true}), "a+b%2Bc");
    EXPECT_EQ(encode("\xC3\xA9", uripp::unreserved_chars), "%C3%A9");
}

TEST(percent_encoding, encode_writes_every_byte_outside_the_set_as_uppercase_hex) {
    std::string expected;
    for (const char c : all_bytes()) {
        expected += percent_encoded(c, true);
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

TEST(percent_encoding, decode_examples) {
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
        every += percent_encoded(c, false);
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

TEST(percent_encoding, validate_examples) {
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

TEST(percent_encoding, the_buffer_forms_return_the_length_written) {
    using buffer = std::array<char, 8>&;
    static_assert(
        std::is_same_v<decltype(encode(std::declval<buffer>(), "", uripp::path_chars)), uripp::result<std::size_t>>);
    static_assert(std::is_same_v<decltype(decode(std::declval<buffer>(), "")), uripp::result<std::size_t>>);
    static_assert(std::is_same_v<decltype(encoded_size("", uripp::path_chars)), std::size_t>);
    static_assert(std::is_same_v<decltype(decoded_size("")), uripp::result<std::size_t>>);
    // Not "": libc++ does not mark the construction of a std::string_view from a pointer noexcept.
    static_assert(noexcept(encode(std::declval<buffer>(), std::string_view{}, uripp::path_chars)));
    static_assert(noexcept(decode(std::declval<buffer>(), std::string_view{})));
    static_assert(
        noexcept(encoded_size(std::string_view{}, uripp::path_chars)) && noexcept(decoded_size(std::string_view{})));
    static_assert(noexcept(decoded_equals(std::string_view{}, std::string_view{})) &&
        noexcept(decoded_iequals(std::string_view{}, std::string_view{})));
    SUCCEED();
}

TEST(percent_encoding, a_non_const_string_is_a_buffer_only_before_a_text) {
    using text = std::string&;
    static_assert(
        std::is_same_v<decltype(decode(std::declval<text>(), std::declval<text>())), uripp::result<std::size_t>>);
    static_assert(std::is_same_v<decltype(decode(std::declval<text>())), uripp::result<std::string>>);
    static_assert(
        std::is_same_v<decltype(decode(std::declval<text>(), {.plus_as_space = true})), uripp::result<std::string>>);
    static_assert(
        std::is_same_v<decltype(decode(std::declval<text>(), uripp::decode_options{})), uripp::result<std::string>>);
    static_assert(std::is_same_v<decltype(encode(std::declval<text>(), uripp::path_chars, {})), std::string>);
    SUCCEED();
}

TEST(percent_encoding, encode_into_a_buffer_examples) {
    std::array<char, 5> five{'?', '?', '?', '?', '?'};
    EXPECT_EQ(encode(five, "a b", uripp::path_chars), 5U);
    EXPECT_EQ(text_of(five), "a%20b");
    std::array<char, 4> four{'?', '?', '?', '?'};
    EXPECT_EQ(error_of(encode(four, "a b", uripp::path_chars)), error::no_space);
    EXPECT_EQ(text_of(four), "????");
    EXPECT_EQ(encode(std::span<char>{}, "", uripp::path_chars), 0U);
    EXPECT_EQ(error_of(encode(std::span<char>{}, "a", uripp::path_chars)), error::no_space);
}

TEST(percent_encoding, encoded_size_examples) {
    EXPECT_EQ(encoded_size("", uripp::path_chars), 0U);
    EXPECT_EQ(encoded_size("a b", uripp::path_chars), 5U);
    EXPECT_EQ(encoded_size("a b+c", uripp::param_chars, {.space_as_plus = true}), 7U);
    EXPECT_EQ(encoded_size(all_bytes(), charset{}), 768U);
}

TEST(percent_encoding, encode_into_a_buffer_of_the_exact_size_or_one_byte_short) {
    const std::vector<charset> sets{
        uripp::unreserved_chars, uripp::path_chars, uripp::param_chars, charset{}, charset{all_bytes()}};
    const std::vector<std::string> inputs{"", "a", " ", "%", "+", "a b+c%41", all_bytes()};
    for (const charset& allowed : sets) {
        for (const bool plus : {false, true}) {
            const uripp::encode_options options{.space_as_plus = plus};
            for (const std::string& bytes : inputs) {
                const std::string expected = encode(bytes, allowed, options);
                EXPECT_EQ(encoded_size(bytes, allowed, options), expected.size()) << expected;
                std::string exact(expected.size(), '?');
                EXPECT_EQ(encode(exact, bytes, allowed, options), expected.size()) << expected;
                EXPECT_EQ(exact, expected);
                std::string longer(expected.size() + 2, '?');
                EXPECT_EQ(encode(longer, bytes, allowed, options), expected.size()) << expected;
                EXPECT_EQ(longer, expected + "??");
                if (!expected.empty()) {
                    std::string short_by_one(expected.size() - 1, '?');
                    EXPECT_EQ(error_of(encode(short_by_one, bytes, allowed, options)), error::no_space) << expected;
                    EXPECT_EQ(short_by_one, std::string(expected.size() - 1, '?'));
                }
            }
        }
    }
}

TEST(percent_encoding, decode_into_a_buffer_examples) {
    std::array<char, 5> five{'?', '?', '?', '?', '?'};
    EXPECT_EQ(decode(five, "a%20b+c", {.plus_as_space = true}), 5U);
    EXPECT_EQ(text_of(five), "a b c");
    std::array<char, 2> two{'?', '?'};
    EXPECT_EQ(error_of(decode(two, "a%20b")), error::no_space);
    EXPECT_EQ(text_of(two), "??");
    // Text without a decoded form is reported as such, whatever the buffer.
    std::array<char, 1> one{'?'};
    EXPECT_EQ(error_of(decode(one, "a%2")), error::invalid_percent_encoding);
    EXPECT_EQ(text_of(one), "?");
    EXPECT_EQ(error_of(decode(std::span<char>{}, "%zz")), error::invalid_percent_encoding);
    EXPECT_EQ(decode(std::span<char>{}, ""), 0U);
}

TEST(percent_encoding, decode_in_place_example) {
    std::array<char, 5> buffer{'a', '%', '2', '0', 'b'};
    EXPECT_EQ(decode(buffer, text_of(buffer)), 3U);
    EXPECT_EQ(text_of(buffer), "a b0b");
}

TEST(percent_encoding, decoded_size_examples) {
    EXPECT_EQ(decoded_size(""), 0U);
    EXPECT_EQ(decoded_size("a%20b"), 3U);
    EXPECT_EQ(decoded_size("a+b"), 3U);
    EXPECT_EQ(decoded_size("%2541"), 3U);
    EXPECT_EQ(error_of(decoded_size("a%2")), error::invalid_percent_encoding);
    EXPECT_EQ(error_of(decoded_size("%%41")), error::invalid_percent_encoding);
}

TEST(percent_encoding, decode_into_a_buffer_agrees_with_decode) {
    for (const std::string& text : percent_texts()) {
        for (const bool plus : {false, true}) {
            const uripp::decode_options options{.plus_as_space = plus};
            const uripp::result<std::string> expected = decode(text, options);
            const std::string untouched(text.size() + 2, '?');
            std::string roomy = untouched;
            const uripp::result<std::size_t> written = decode(roomy, text, options);
            if (!expected) {
                EXPECT_EQ(error_of(decoded_size(text)), expected.error()) << text;
                EXPECT_EQ(error_of(written), expected.error()) << text;
                EXPECT_EQ(roomy, untouched) << text;
                continue;
            }
            const std::size_t length = expected->size();
            EXPECT_LE(length, text.size()) << text;
            EXPECT_EQ(decoded_size(text), length) << text;
            EXPECT_EQ(written, length) << text;
            EXPECT_EQ(roomy, *expected + untouched.substr(length)) << text;
            std::string exact(length, '?');
            EXPECT_EQ(decode(exact, text, options), length) << text;
            EXPECT_EQ(exact, *expected) << text;
            if (length > 0) {
                std::string short_by_one(length - 1, '?');
                EXPECT_EQ(error_of(decode(short_by_one, text, options)), error::no_space) << text;
                EXPECT_EQ(short_by_one, untouched.substr(0, length - 1)) << text;
            }
        }
    }
}

TEST(percent_encoding, decode_in_place_agrees_with_decode) {
    for (const std::string& text : percent_texts()) {
        for (const bool plus : {false, true}) {
            const uripp::decode_options options{.plus_as_space = plus};
            const uripp::result<std::string> expected = decode(text, options);
            std::string buffer = text + "??";
            const uripp::result<std::size_t> written =
                decode(buffer, std::string_view{buffer}.substr(0, text.size()), options);
            if (!expected) {
                EXPECT_EQ(error_of(written), expected.error()) << text;
                EXPECT_EQ(buffer, text + "??") << text;
                continue;
            }
            const std::size_t length = expected->size();
            EXPECT_EQ(written, length) << text;
            EXPECT_EQ(buffer.substr(0, length), *expected) << text;
            EXPECT_EQ(buffer.substr(length), text.substr(length) + "??") << text;
        }
    }
}

TEST(percent_encoding, decoded_equals_examples) {
    EXPECT_TRUE(decoded_equals("caf%C3%A9", "caf\xC3\xA9"));
    EXPECT_TRUE(decoded_equals("a%2Fb", "a/b"));
    EXPECT_FALSE(decoded_equals("a+b", "a b"));
    EXPECT_TRUE(decoded_equals("a+b", "a b", {.plus_as_space = true}));
    EXPECT_TRUE(decoded_iequals("%55sers", "users"));
    EXPECT_FALSE(decoded_equals("%55sers", "users"));
    EXPECT_FALSE(decoded_equals("%zz", "%zz"));
    EXPECT_TRUE(decoded_equals("", ""));
    EXPECT_FALSE(decoded_equals("", "a"));
    EXPECT_FALSE(decoded_equals("a", ""));
}

TEST(percent_encoding, decoded_equals_takes_the_bytes_as_they_are) {
    EXPECT_FALSE(decoded_equals("a%41", "a%41"));
    EXPECT_TRUE(decoded_equals("a%2541", "a%41"));
    EXPECT_TRUE(decoded_equals("a%2B", "a+", {.plus_as_space = true}));
    EXPECT_FALSE(decoded_equals("a+", "a+", {.plus_as_space = true}));
    EXPECT_TRUE(decoded_equals("%00", "\0"sv));
}

TEST(percent_encoding, decoded_iequals_ignores_the_case_of_ascii_letters_only) {
    EXPECT_TRUE(decoded_iequals("AbC", "aBc"));
    EXPECT_TRUE(decoded_iequals("%41", "a"));
    EXPECT_TRUE(decoded_iequals("%2f", "/"));
    EXPECT_FALSE(decoded_iequals("@", "`"));
    EXPECT_FALSE(decoded_iequals("\xC0", "\xE0"));
    EXPECT_FALSE(decoded_iequals("ab", "a"));
}

TEST(percent_encoding, decoded_equals_is_false_without_a_decoded_form) {
    for (const std::string_view text : {"%"sv, "a%"sv, "%4"sv, "%4g"sv, "%zz"sv, "%%41"sv, "%41%"sv}) {
        for (const bool plus : {false, true}) {
            EXPECT_FALSE(decoded_equals(text, text, {.plus_as_space = plus})) << text;
            EXPECT_FALSE(decoded_iequals(text, text, {.plus_as_space = plus})) << text;
        }
    }
    EXPECT_FALSE(decoded_equals("%%41", "%A"));
    EXPECT_FALSE(decoded_iequals("%41%", "a%"));
}

auto ascii_lowered(std::string bytes) -> std::string {
    for (char& c : bytes) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return bytes;
}

TEST(percent_encoding, decoded_equals_agrees_with_decoding_then_comparing) {
    const std::vector<std::string> texts = all_texts("%2aA+", 4);
    std::set<std::string> candidates;
    for (const std::string& bytes : all_texts("aA*+ %", 2)) {
        candidates.insert(bytes);
    }
    for (const std::string& text : texts) {
        for (const bool plus : {false, true}) {
            if (const uripp::result<std::string> decoded = decode(text, {.plus_as_space = plus})) {
                candidates.insert(*decoded);
            }
        }
    }
    for (const std::string& text : texts) {
        for (const bool plus : {false, true}) {
            const uripp::decode_options options{.plus_as_space = plus};
            const uripp::result<std::string> decoded = decode(text, options);
            for (const std::string& bytes : candidates) {
                const bool equal = decoded.has_value() && *decoded == bytes;
                const bool iequal = decoded.has_value() && ascii_lowered(*decoded) == ascii_lowered(bytes);
                if (decoded_equals(text, bytes, options) != equal || decoded_iequals(text, bytes, options) != iequal) {
                    ADD_FAILURE() << '"' << text << "\" \"" << bytes << "\" plus_as_space " << plus;
                }
            }
        }
    }
}

TEST(percent_encoding, the_buffer_forms_sizes_and_comparisons_never_allocate) {
    std::array<char, 16> out{};
    std::array<char, 5> in_place{'a', '%', '2', '0', 'b'};
    const allocations_since counter;
    const uripp::result<std::size_t> encoded = encode(out, "a b/%", uripp::path_chars);
    const uripp::result<std::size_t> encoded_short = encode(std::span{out}.first(2), "a b", uripp::path_chars);
    const uripp::result<std::size_t> decoded = decode(out, "a%20b+c", {.plus_as_space = true});
    const uripp::result<std::size_t> decoded_short = decode(std::span{out}.first(1), "ab");
    const uripp::result<std::size_t> invalid = decode(out, "a%2");
    const uripp::result<std::size_t> decoded_in_place = decode(in_place, text_of(in_place));
    const std::size_t encoded_length = encoded_size("a b", uripp::path_chars);
    const uripp::result<std::size_t> decoded_length = decoded_size("a%20b");
    const bool equal = decoded_equals("a%2Fb", "a/b");
    const bool iequal = decoded_iequals("%55sers", "users");
    const std::size_t allocations = counter.all();
    EXPECT_EQ(allocations, 0U);
    EXPECT_EQ(encoded, 9U);
    EXPECT_EQ(error_of(encoded_short), error::no_space);
    EXPECT_EQ(decoded, 5U);
    EXPECT_EQ(error_of(decoded_short), error::no_space);
    EXPECT_EQ(error_of(invalid), error::invalid_percent_encoding);
    EXPECT_EQ(decoded_in_place, 3U);
    EXPECT_EQ(encoded_length, 5U);
    EXPECT_EQ(decoded_length, 3U);
    EXPECT_TRUE(equal);
    EXPECT_TRUE(iequal);
}

TEST(percent_encoding, encode_and_decode_allocate_once) {
    const std::string bytes(40, ' ');
    const allocations_since counter;
    const std::string encoded = encode(bytes, uripp::path_chars);
    const std::size_t after_encode = counter.large();
    const uripp::result<std::string> decoded = decode(encoded);
    const std::size_t after_decode = counter.large();
    EXPECT_EQ(after_encode, 1U);
    EXPECT_EQ(after_decode, 2U);
    EXPECT_EQ(decoded, bytes);
}

TEST(percent_encoding, the_fuzz_invariants_hold_for_each_charset_and_option) {
    const std::vector<std::string> texts = percent_texts();
    for (std::size_t i = 0; i < texts.size(); ++i) {
        EXPECT_EQ(uripp_test::percent_input_mismatch(static_cast<char>(i % 16) + texts[i]), std::nullopt);
    }
    for (char choice = 0; choice < 16; ++choice) {
        EXPECT_EQ(uripp_test::percent_input_mismatch(choice + all_bytes()), std::nullopt);
    }
}

} // namespace
