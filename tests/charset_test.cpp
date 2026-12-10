#include "test_support.hpp"
#include "uripp/charset.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::charset;
using uripp_test::all_bytes;
using uripp_test::members;
using uripp_test::sorted_set;
using uripp_test::sub_delims;
using uripp_test::unreserved;
using namespace std::string_view_literals;

TEST(charset, empty_charset_contains_no_byte) {
    EXPECT_EQ(members(charset{}), "");
    EXPECT_EQ(members(charset{""}), "");
}

TEST(charset, charset_from_string_holds_exactly_its_bytes) {
    EXPECT_EQ(members(charset{"zay"}), "ayz");
    EXPECT_EQ(members(charset{"aa"}), "a");
    const std::string with_nul{"\0\x7F\x80\xFF", 4};
    EXPECT_EQ(members(charset{with_nul}), with_nul);
    EXPECT_EQ(members(charset{all_bytes()}), all_bytes());
}

TEST(charset, charset_takes_bytes_as_unsigned) {
    const charset high{"\xC3\xA9"};
    EXPECT_TRUE(high.contains('\xC3'));
    EXPECT_TRUE(high.contains(static_cast<char>(0xA9)));
    EXPECT_FALSE(high.contains('\x43'));
    EXPECT_FALSE(high.contains('\x29'));
}

TEST(charset, charset_union_difference_and_equality) {
    const charset ab{"ab"};
    const charset bc{"bc"};
    EXPECT_EQ(members(ab | bc), "abc");
    EXPECT_EQ(members(ab - bc), "a");
    EXPECT_EQ(members(bc - ab), "c");
    EXPECT_EQ(members(ab - ab), "");
    EXPECT_EQ(ab | charset{}, ab);
    EXPECT_EQ(ab | bc, charset{"cba"});
    EXPECT_NE(ab, bc);
    EXPECT_EQ(charset{all_bytes()} - charset{all_bytes()}, charset{});
}

TEST(charset, public_charsets_hold_the_bytes_of_rfc_3986) {
    const std::string u = unreserved();
    const std::string s{sub_delims};
    const std::vector<std::pair<charset, std::string>> cases{
        {uripp::unreserved_chars, u},
        {uripp::gen_delim_chars, ":/?#[]@"},
        {uripp::sub_delim_chars, s},
        {uripp::pchars, u + s + ":@"},
        {uripp::userinfo_chars, u + s + ":"},
        {uripp::user_chars, u + s},
        {uripp::password_chars, u + s + ":"},
        {uripp::host_name_chars, u + s},
        {uripp::path_chars, u + s + ":@/"},
        {uripp::segment_chars, u + s + ":@"},
        {uripp::query_chars, u + s + ":@/?"},
        {uripp::param_chars, u + "!$'()*,;" + ":@/?"},
        {uripp::fragment_chars, u + s + ":@/?"},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        EXPECT_EQ(members(cases[i].first), sorted_set(cases[i].second)) << "case " << i;
    }
}

TEST(charset, charsets_of_single_rules_hold_the_bytes_of_rfc_3986) {
    const std::string u = unreserved();
    const std::string s{sub_delims};
    const std::string alpha{uripp_test::alpha};
    const std::string digit{uripp_test::digit};
    const std::vector<std::pair<charset, std::string>> cases{
        {uripp::alpha_chars, alpha},
        {uripp::digit_chars, digit},
        {uripp::hexdig_chars, "0123456789ABCDEFabcdef"},
        {uripp::scheme_chars, alpha + digit + "+-."},
        {uripp::segment_nc_chars, u + s + "@"},
        {uripp::ipvfuture_chars, u + s + ":"},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        EXPECT_EQ(members(cases[i].first), sorted_set(cases[i].second)) << "case " << i;
    }
}

TEST(charset, param_chars_exclude_separators_and_hash) {
    for (const char c : "&=+#"sv) {
        EXPECT_FALSE(uripp::param_chars.contains(c)) << c;
    }
    EXPECT_TRUE(uripp::param_chars.contains(';'));
    EXPECT_FALSE((uripp::param_chars - charset{";"}).contains(';'));
}

TEST(charset, bytes_never_allowed_are_in_no_public_charset) {
    std::string never = "\"<>\\^`{|}%";
    for (int b = 0; b <= 0x20; ++b) {
        never.push_back(static_cast<char>(b));
    }
    for (int b = 0x7F; b <= 0xFF; ++b) {
        never.push_back(static_cast<char>(b));
    }
    const std::vector<charset> sets{uripp::alpha_chars, uripp::digit_chars, uripp::hexdig_chars,
        uripp::unreserved_chars, uripp::gen_delim_chars, uripp::sub_delim_chars, uripp::scheme_chars, uripp::pchars,
        uripp::userinfo_chars, uripp::user_chars, uripp::password_chars, uripp::host_name_chars, uripp::path_chars,
        uripp::segment_chars, uripp::segment_nc_chars, uripp::query_chars, uripp::param_chars, uripp::fragment_chars,
        uripp::ipvfuture_chars};
    for (const charset& set : sets) {
        for (const char c : never) {
            EXPECT_FALSE(set.contains(c)) << static_cast<int>(static_cast<unsigned char>(c));
        }
    }
}

} // namespace
