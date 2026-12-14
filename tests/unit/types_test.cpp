#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

namespace {

using uripp::decode_options;
using uripp::encode_options;
using uripp::ipvfuture;
using uripp::parse_options;
using uripp::query_rules;
using uripp::scheme_info;

TEST(types, enumerations_are_one_byte) {
    static_assert(std::is_same_v<std::underlying_type_t<uripp::grammar>, std::uint8_t>);
    static_assert(std::is_same_v<std::underlying_type_t<uripp::reference_kind>, std::uint8_t>);
    static_assert(std::is_same_v<std::underlying_type_t<uripp::host_kind>, std::uint8_t>);
}

TEST(types, structures_are_aggregates) {
    static_assert(std::is_aggregate_v<parse_options>);
    static_assert(std::is_aggregate_v<query_rules>);
    static_assert(std::is_aggregate_v<encode_options>);
    static_assert(std::is_aggregate_v<decode_options>);
    static_assert(std::is_aggregate_v<scheme_info>);
    static_assert(std::is_aggregate_v<ipvfuture>);
}

TEST(types, parse_options_defaults) {
    static_assert(parse_options{}.max_input_length == 8'000'000);
    EXPECT_EQ(parse_options{}.max_input_length, 8'000'000U);
}

TEST(types, query_rules_defaults) {
    constexpr query_rules rules;
    EXPECT_FALSE(rules.semicolon_separator);
    EXPECT_FALSE(rules.plus_as_space);
    EXPECT_FALSE(rules.case_insensitive_keys);
    EXPECT_EQ(rules.max_params, 10'000U);
}

TEST(types, encode_and_decode_options_defaults) {
    EXPECT_FALSE(encode_options{}.space_as_plus);
    EXPECT_FALSE(decode_options{}.plus_as_space);
}

TEST(types, scheme_info_defaults) {
    constexpr scheme_info info;
    EXPECT_EQ(info.default_port, std::nullopt);
    EXPECT_FALSE(info.empty_path_as_slash);
}

TEST(types, ipvfuture_default_is_empty) {
    constexpr ipvfuture empty;
    EXPECT_TRUE(empty.version.empty());
    EXPECT_TRUE(empty.address.empty());
}

TEST(types, designated_initializers_set_the_named_members_only) {
    constexpr query_rules rules{.plus_as_space = true, .max_params = 5};
    EXPECT_FALSE(rules.semicolon_separator);
    EXPECT_TRUE(rules.plus_as_space);
    EXPECT_FALSE(rules.case_insensitive_keys);
    EXPECT_EQ(rules.max_params, 5U);

    constexpr scheme_info info{.default_port = std::uint16_t{389}};
    EXPECT_EQ(info.default_port, std::uint16_t{389});
    EXPECT_FALSE(info.empty_path_as_slash);

    constexpr std::string_view text = "vF.a:b";
    constexpr ipvfuture future{.version = text.substr(1, 1), .address = text.substr(3)};
    EXPECT_EQ(future.version, "F");
    EXPECT_EQ(future.address, "a:b");
    EXPECT_EQ(future.address.data(), text.data() + 3);
}

} // namespace
