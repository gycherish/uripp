#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace {

using uripp::error;
using uripp::params_view;
using uripp::query_rules;
using uripp_test::error_of;

// Query parameters (design section 9)

/// The view of the parameters of a query the library has validated.
auto params_of(std::string_view query, const query_rules& rules = {}) -> params_view {
    return uripp::detail::access::construct<params_view>(query, rules);
}

/// Each parameter as "key" or "key=value", and its original text.
auto listed(const params_view& view) -> std::vector<std::string> {
    std::vector<std::string> out;
    for (const uripp::param_view param : view) {
        std::string item{param.key()};
        if (param.has_value()) {
            item.append("=").append(param.value());
        }
        EXPECT_EQ(item, param.text());
        out.push_back(item);
    }
    return out;
}

TEST(params_view, params_view_models_a_borrowed_forward_view) {
    static_assert(std::ranges::forward_range<params_view>);
    static_assert(std::ranges::borrowed_range<params_view>);
    static_assert(std::ranges::view<params_view>);
    static_assert(std::forward_iterator<params_view::iterator>);
    static_assert(std::ranges::forward_range<decltype(params_of("").find_all(""))>);
}

TEST(params_view, params_splitting) {
    using items = std::vector<std::string>;
    EXPECT_EQ(listed(params_of("")), items{});
    EXPECT_EQ(listed(params_of("a=1&&b")), (items{"a=1", "", "b"}));
    EXPECT_EQ(listed(params_of("&")), (items{"", ""}));
    EXPECT_EQ(listed(params_of("a=1;b=2")), (items{"a=1;b=2"}));
    EXPECT_EQ(listed(params_of("a=1;b=2&c", {.semicolon_separator = true})), (items{"a=1", "b=2", "c"}));

    const params_view view = params_of("a=1&&b&a==b&c=");
    EXPECT_EQ(view.size(), 5U);
    EXPECT_FALSE(view.empty());
    EXPECT_EQ(view[0].key(), "a");
    EXPECT_EQ(view[0].value(), "1");
    EXPECT_TRUE(view[1].key().empty());
    EXPECT_FALSE(view[1].has_value());
    EXPECT_EQ(view[2].key(), "b");
    EXPECT_FALSE(view[2].has_value());
    EXPECT_TRUE(view[2].value().empty());
    EXPECT_EQ(view[3].key(), "a");
    EXPECT_EQ(view[3].value(), "=b");
    EXPECT_TRUE(view[4].has_value());
    EXPECT_TRUE(view[4].value().empty());

    const params_view empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_EQ(empty.size(), 0U);
    EXPECT_EQ(empty.begin(), empty.end());
}

TEST(params_view, param_text_points_into_the_query) {
    constexpr std::string_view query = "a=1&bb&=c";
    std::vector<std::size_t> offsets;
    for (const uripp::param_view param : params_of(query)) {
        offsets.push_back(static_cast<std::size_t>(param.text().data() - query.data()));
    }
    EXPECT_EQ(offsets, (std::vector<std::size_t>{0, 4, 7}));
    auto it = params_of(query).begin();
    const auto old = it++;
    EXPECT_EQ(old->text(), "a=1");
    EXPECT_EQ(it->text().data(), query.data() + 4);
}

TEST(params_view, decoded_keys_and_values) {
    const params_view plain = params_of("a%26b=c+d%3D&e%2Bf");
    EXPECT_EQ(plain[0].decoded_key(), "a&b");
    EXPECT_EQ(plain[0].decoded_value(), "c+d=");
    EXPECT_EQ(plain[1].decoded_key(), "e+f");
    EXPECT_EQ(plain[1].decoded_value(), "");
    const params_view form = params_of("a+b=c+d%2B", {.plus_as_space = true});
    EXPECT_EQ(form[0].decoded_key(), "a b");
    EXPECT_EQ(form[0].decoded_value(), "c d+");
}

TEST(params_view, find_compares_decoded_keys) {
    const params_view view = params_of("x=0&a%62=1&ab=2&AB=3&a+b=4");
    EXPECT_EQ(view.find("ab")->value(), "1");
    EXPECT_EQ(view.find("AB")->value(), "3");
    EXPECT_EQ(view.find("a+b")->value(), "4");
    EXPECT_EQ(view.find("a"), view.end());
    EXPECT_EQ(view.find("abc"), view.end());
    EXPECT_TRUE(view.contains("x"));
    EXPECT_FALSE(view.contains("y"));
    EXPECT_FALSE(view.contains(""));

    const params_view insensitive = params_of("x=0&Ab=1", {.case_insensitive_keys = true});
    EXPECT_EQ(insensitive.find("aB")->value(), "1");
    const params_view form = params_of("a+b=1", {.plus_as_space = true});
    EXPECT_EQ(form.find("a b")->value(), "1");
    EXPECT_EQ(form.find("a+b"), form.end());
    EXPECT_TRUE(params_of("&").contains(""));
}

TEST(params_view, find_all_yields_every_parameter_with_the_key) {
    const params_view view = params_of("a=1&b=2&a=3&A=4&a", {.case_insensitive_keys = true});
    std::vector<std::string_view> values;
    for (const uripp::param_view param : view.find_all("a")) {
        values.push_back(param.text());
    }
    EXPECT_EQ(values, (std::vector<std::string_view>{"a=1", "a=3", "A=4", "a"}));
    EXPECT_TRUE(std::ranges::empty(view.find_all("c")));
}

TEST(params_view, to_vector_and_its_limit) {
    const params_view view = params_of("a&b&c", {.max_params = 3});
    const auto all = view.to_vector();
    ASSERT_TRUE(all.has_value());
    ASSERT_EQ(all->size(), 3U);
    EXPECT_EQ((*all)[2].key(), "c");

    const params_view over = params_of("a&bb&c", {.max_params = 2});
    EXPECT_EQ(error_of(over.to_vector()), error::too_many_params);
    const params_view none = params_of("a", {.max_params = 0});
    EXPECT_EQ(error_of(none.to_vector()), error::too_many_params);
    const params_view empty = params_of("", {.max_params = 0});
    EXPECT_TRUE(empty.to_vector().has_value());
}

TEST(params_view, to_vector_default_limit_is_10000) {
    std::string query = "a";
    for (int i = 1; i < 10'000; ++i) {
        query += "&a";
    }
    EXPECT_EQ(params_of(query).to_vector()->size(), 10'000U);
    query += "&a";
    EXPECT_EQ(error_of(params_of(query).to_vector()), error::too_many_params);
}

TEST(params_view, param_iterators_outlive_their_view) {
    constexpr std::string_view query = "x=1&y=2";
    params_view::iterator it;
    {
        const params_view view = params_of(query);
        it = view.find("y");
    }
    EXPECT_EQ(it->value(), "2");
    EXPECT_EQ(it->text().data(), query.data() + 4);
}

TEST(params_view, only_the_default_constructors_are_public) {
    static_assert(std::is_nothrow_default_constructible_v<params_view>);
    static_assert(!std::is_constructible_v<params_view, std::string_view, const query_rules&>);
    static_assert(std::is_nothrow_default_constructible_v<uripp::param_view>);
    static_assert(!std::is_constructible_v<uripp::param_view, std::string_view, std::size_t, bool>);
}

} // namespace
