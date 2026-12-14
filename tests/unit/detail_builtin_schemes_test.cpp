#include "uripp/detail/builtin_schemes.hpp"
#include "uripp/detail/parser.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string_view>

namespace {

using uripp::detail::builtin_schemes;

TEST(detail_builtin_schemes, names_are_lowercase_schemes) {
    for (const auto& entry : builtin_schemes) {
        const std::string_view name = entry.name;
        EXPECT_FALSE(name.empty());
        EXPECT_EQ(uripp::detail::scheme_length(name), name.size()) << name;
        for (const char c : name) {
            EXPECT_FALSE(c >= 'A' && c <= 'Z') << name;
        }
    }
}

TEST(detail_builtin_schemes, names_are_distinct) {
    for (std::size_t i = 0; i < builtin_schemes.size(); ++i) {
        for (std::size_t j = i + 1; j < builtin_schemes.size(); ++j) {
            EXPECT_NE(builtin_schemes[i].name, builtin_schemes[j].name);
        }
    }
}

} // namespace
