#include "uripp/detail/params.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

namespace {

using uripp::query_rules;

constexpr query_rules plain{};
constexpr query_rules plus{.plus_as_space = true};
constexpr query_rules caseless{.case_insensitive_keys = true};

TEST(detail_params, separators_are_ampersands_and_semicolons_when_enabled) {
    using uripp::detail::is_param_separator;
    for (int i = 0; i < 256; ++i) {
        const char c = static_cast<char>(i);
        EXPECT_EQ(is_param_separator(c, false), c == '&') << i;
        EXPECT_EQ(is_param_separator(c, true), c == '&' || c == ';') << i;
    }
}

TEST(detail_params, param_key_equals_compares_the_decoded_key) {
    using uripp::detail::param_key_equals;
    EXPECT_TRUE(param_key_equals("", "", plain));
    EXPECT_TRUE(param_key_equals("a%20b", "a b", plain));
    EXPECT_FALSE(param_key_equals("a", "ab", plain));
    EXPECT_FALSE(param_key_equals("ab", "a", plain));

    EXPECT_TRUE(param_key_equals("a+b", "a+b", plain));
    EXPECT_FALSE(param_key_equals("a+b", "a b", plain));
    EXPECT_TRUE(param_key_equals("a+b", "a b", plus));
    EXPECT_FALSE(param_key_equals("a+b", "a+b", plus));
    EXPECT_TRUE(param_key_equals("a%2Bb", "a+b", plus));

    EXPECT_FALSE(param_key_equals("Key", "kEY", plain));
    EXPECT_TRUE(param_key_equals("Key", "kEY", caseless));
    EXPECT_TRUE(param_key_equals("%4b", "k", caseless));
    EXPECT_FALSE(param_key_equals("%C3%A9", "\xC3\x89", caseless));
}

TEST(detail_params, param_keys_equal_compares_two_decoded_keys) {
    using uripp::detail::param_keys_equal;
    EXPECT_TRUE(param_keys_equal("", "", plain));
    EXPECT_TRUE(param_keys_equal("a%62", "%61b", plain));
    EXPECT_FALSE(param_keys_equal("ab", "a", plain));

    EXPECT_FALSE(param_keys_equal("a+b", "a%20b", plain));
    EXPECT_TRUE(param_keys_equal("a+b", "a%20b", plus));
    EXPECT_FALSE(param_keys_equal("a+b", "a%2Bb", plus));

    EXPECT_FALSE(param_keys_equal("%41", "a", plain));
    EXPECT_TRUE(param_keys_equal("%41", "a", caseless));
    EXPECT_TRUE(param_keys_equal("Key", "%6b%45y", caseless));
}

} // namespace
