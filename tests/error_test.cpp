#include "test_support.hpp"
#include "uripp/error.hpp"
#include "uripp/parse.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace {

using uripp::error;
using uripp_test::error_of;

constexpr std::array all_errors{
    error::input_too_long,
    error::result_too_long,
    error::invalid_character,
    error::invalid_percent_encoding,
    error::missing_scheme,
    error::scheme_not_allowed,
    error::fragment_not_allowed,
    error::invalid_ip_literal,
    error::invalid_port,
    error::colon_in_first_segment,
    error::port_out_of_range,
    error::delimiter_in_decoded_host,
    error::too_many_params,
    error::base_not_uri,
    error::missing_leading_slash,
    error::no_space,
};

auto message_of(error e) -> std::string { return make_error_code(e).message(); }

TEST(error, max_length_is_two_to_the_thirty_first_minus_one) {
    static_assert(std::is_same_v<decltype(uripp::max_length), const std::size_t>);
    EXPECT_EQ(uripp::max_length, 2'147'483'647U);
    EXPECT_EQ(uripp::max_length, (std::size_t{1} << 31U) - 1);
    EXPECT_GE(uripp::max_length, 8'000'000U);
}

TEST(error, sixteen_errors_numbered_in_order_from_one) {
    static_assert(std::is_enum_v<error> && !std::is_convertible_v<error, int>);
    static_assert(std::is_same_v<std::underlying_type_t<error>, std::uint8_t>);
    static_assert(sizeof(error) == 1);
    static_assert(all_errors.size() == 16);
    for (std::size_t i = 0; i < all_errors.size(); ++i) {
        EXPECT_EQ(static_cast<std::size_t>(all_errors[i]), i + 1);
    }
}

TEST(error, result_is_expected_of_error) {
    static_assert(std::is_same_v<uripp::result<int>, std::expected<int, error>>);
    static_assert(std::is_same_v<uripp::result<void>, std::expected<void, error>>);
    const uripp::result<int> value = 7;
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, 7);
    EXPECT_EQ(error_of(value), std::nullopt);
    const uripp::result<int> failed = std::unexpected{error::invalid_port};
    EXPECT_EQ(error_of(failed), error::invalid_port);
}

TEST(error, an_error_converts_to_an_error_code) {
    static_assert(std::is_error_code_enum_v<error>);
    static_assert(std::is_convertible_v<error, std::error_code>);
    static_assert(noexcept(uripp::make_error_code(error::input_too_long)));
    static_assert(noexcept(uripp::uri_error_category()));
    for (const error e : all_errors) {
        SCOPED_TRACE(message_of(e));
        const std::error_code ec = e;
        EXPECT_EQ(ec, uripp::make_error_code(e));
        EXPECT_EQ(ec, e);
        EXPECT_EQ(ec.value(), static_cast<int>(e));
        EXPECT_TRUE(static_cast<bool>(ec));
        EXPECT_EQ(&ec.category(), &uripp::uri_error_category());
        EXPECT_EQ(std::string_view{ec.category().name()}, "uripp");
    }
}

TEST(error, make_error_code_is_found_by_argument_dependent_lookup) {
    const error e = error::too_many_params;
    EXPECT_EQ(make_error_code(e), uripp::make_error_code(e));
}

TEST(error, each_error_has_its_own_english_message) {
    std::set<std::string> seen;
    for (const error e : all_errors) {
        const std::string message = message_of(e);
        EXPECT_FALSE(message.empty());
        EXPECT_NE(message, "unknown error");
        EXPECT_EQ(uripp::uri_error_category().message(static_cast<int>(e)), message);
        EXPECT_TRUE(seen.insert(message).second) << message;
        for (const char c : message) {
            EXPECT_TRUE(c >= ' ' && c <= '~') << message;
        }
    }
}

TEST(error, the_two_length_errors_differ) {
    EXPECT_EQ(message_of(error::input_too_long), "the input is longer than the maximum input length");
    EXPECT_EQ(message_of(error::result_too_long), "the result is longer than the maximum length");
}

TEST(error, the_errors_of_the_origin_form) {
    EXPECT_EQ(message_of(error::missing_leading_slash), "the origin-form does not start with '/'");
    EXPECT_EQ(message_of(error::fragment_not_allowed), "an absolute URI or an origin-form cannot have a fragment");
}

TEST(error, the_error_of_a_short_buffer) {
    EXPECT_EQ(message_of(error::no_space), "the buffer is too small for the result");
}

TEST(error, the_message_of_a_value_that_is_no_error) {
    const std::error_category& category = uripp::uri_error_category();
    EXPECT_EQ(category.message(0), "unknown error");
    EXPECT_EQ(category.message(17), "unknown error");
    EXPECT_EQ(category.message(-1), "unknown error");
    EXPECT_EQ(category.message(255), "unknown error");
    // Values beyond the underlying type do not wrap around onto an error.
    EXPECT_EQ(category.message(256), "unknown error");
    EXPECT_EQ(category.message(257), "unknown error");
    EXPECT_EQ(category.message(-255), "unknown error");
    EXPECT_EQ(category.message(2'147'483'647), "unknown error");
    EXPECT_EQ(std::error_code(257, category).message(), "unknown error");
    EXPECT_EQ(category.message(1), message_of(error::input_too_long));
    EXPECT_EQ(category.message(16), message_of(error::no_space));
}

TEST(error, the_category_is_one_object) {
    EXPECT_EQ(&uripp::uri_error_category(), &uripp::uri_error_category());
    EXPECT_TRUE(uripp::uri_error_category() == uripp::make_error_code(error::invalid_port).category());
    EXPECT_TRUE(uripp::uri_error_category() != std::generic_category());
    EXPECT_TRUE(uripp::uri_error_category() != std::system_category());
}

TEST(error, error_codes_of_errors_differ_from_each_other_and_from_no_error) {
    for (const error a : all_errors) {
        for (const error b : all_errors) {
            EXPECT_EQ(std::error_code{a} == std::error_code{b}, a == b);
        }
        EXPECT_NE(std::error_code{a}, std::error_code{});
    }
}

TEST(error, the_default_error_condition_is_the_same_value_in_the_same_category) {
    for (const error e : all_errors) {
        SCOPED_TRACE(message_of(e));
        const std::error_code ec = e;
        const std::error_condition condition = ec.default_error_condition();
        EXPECT_EQ(condition.value(), static_cast<int>(e));
        EXPECT_EQ(&condition.category(), &uripp::uri_error_category());
        EXPECT_EQ(ec, condition);
        EXPECT_EQ(ec, (std::error_condition{static_cast<int>(e), uripp::uri_error_category()}));
    }
}

TEST(error, no_error_condition_of_another_category_matches) {
    for (const error e : all_errors) {
        SCOPED_TRACE(message_of(e));
        const std::error_code ec = e;
        EXPECT_NE(ec, (std::error_condition{static_cast<int>(e), std::generic_category()}));
        EXPECT_NE(ec, std::errc::invalid_argument);
        EXPECT_NE(ec, std::errc::value_too_large);
        EXPECT_NE(ec, std::error_condition{});
    }
}

TEST(error, the_error_of_a_result_converts_to_an_error_code) {
    const uripp::result<uripp::uri_view> r = uripp::parse("http://a b/");
    ASSERT_FALSE(r.has_value());
    const std::error_code ec = r.error();
    EXPECT_EQ(ec, error::invalid_character);
    EXPECT_EQ(ec.message(), "a character is not allowed where it appears");
}

} // namespace
