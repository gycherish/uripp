#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ostream>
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

/// Where a parameter and its key and value are in `query`, as offsets and sizes, and whether it has a value.
struct place {
    std::size_t text{};
    std::size_t size{};
    std::size_t key{};
    std::size_t key_size{};
    std::size_t value{};
    std::size_t value_size{};
    bool has_value{};

    friend auto operator==(const place& a, const place& b) -> bool = default;

    friend auto operator<<(std::ostream& os, const place& p) -> std::ostream& {
        return os << "{" << p.text << "+" << p.size << " key " << p.key << "+" << p.key_size << " value " << p.value
                  << "+" << p.value_size << (p.has_value ? "" : " none") << "}";
    }
};

auto places(std::string_view query, const std::vector<uripp::param_view>& params) -> std::vector<place> {
    const auto at = [query](std::string_view part) -> std::size_t {
        return static_cast<std::size_t>(part.data() - query.data());
    };
    std::vector<place> out;
    out.reserve(params.size());
    for (const uripp::param_view& param : params) {
        out.push_back(place{.text = at(param.text()),
            .size = param.text().size(),
            .key = at(param.key()),
            .key_size = param.key().size(),
            .value = at(param.value()),
            .value_size = param.value().size(),
            .has_value = param.has_value()});
    }
    return out;
}

TEST(params_view, models_a_borrowed_bidirectional_common_view) {
    static_assert(std::ranges::bidirectional_range<params_view>);
    static_assert(std::ranges::common_range<params_view>);
    static_assert(std::ranges::borrowed_range<params_view>);
    static_assert(std::ranges::view<params_view>);
    static_assert(std::bidirectional_iterator<params_view::iterator>);
    static_assert(!std::random_access_iterator<params_view::iterator>);
    static_assert(std::ranges::bidirectional_range<decltype(params_of("").find_all(""))>);
}

TEST(params_view, backward_iteration_reverses_forward_iteration) {
    std::size_t queries = 0;
    for (const std::string& query : uripp_test::all_texts("a=&;", 6)) {
        for (const bool semicolon : {false, true}) {
            SCOPED_TRACE(query + (semicolon ? " with ';'" : ""));
            const params_view view = params_of(query, {.semicolon_separator = semicolon});
            std::vector<uripp::param_view> backward = uripp_test::walked_backward(view);
            std::ranges::reverse(backward);
            EXPECT_EQ(places(query, backward), places(query, {view.begin(), view.end()}));
        }
        ++queries;
    }
    EXPECT_EQ(queries, 5461U);
}

TEST(params_view, backward_iteration_stops_at_the_start_of_the_query) {
    // A query in the middle of a text after its '?', which is not a separator: the step back from the first parameter
    // must stop at the start of the query.
    constexpr std::string_view text = "/p?a=1&b#f";
    const std::string_view query = text.substr(3, 5);
    const std::vector<place> backward = places(text, uripp_test::walked_backward(params_of(query)));
    ASSERT_EQ(backward.size(), 2U);
    EXPECT_EQ(backward[0], (place{.text = 7, .size = 1, .key = 7, .key_size = 1, .value = 8}));
    EXPECT_EQ(backward[1],
        (place{.text = 3, .size = 3, .key = 3, .key_size = 1, .value = 5, .value_size = 1, .has_value = true}));
}

TEST(params_view, decrement_steps_back_one_parameter) {
    constexpr std::string_view query = "a==b;c&&d=";
    const params_view view = params_of(query, {.semicolon_separator = true});
    auto it = view.end();
    const auto old = it--;
    EXPECT_EQ(old, view.end());
    EXPECT_EQ(it->key(), "d");
    EXPECT_TRUE(it->has_value() && it->value().empty());
    --it;
    EXPECT_TRUE(it->text().empty());
    EXPECT_EQ(it->text().data(), query.data() + 7);
    EXPECT_EQ((--it)->text(), "c");
    EXPECT_EQ((--it)->value(), "=b");
    EXPECT_EQ(it, view.begin());
    EXPECT_EQ(std::ranges::prev(view.end(), 3)->text(), "c");
}

TEST(params_view, find_last_compares_decoded_keys_from_the_end) {
    constexpr std::string_view query = "a=1&b=2&a=3&a%62=4&ab=5";
    const params_view view = params_of(query);
    EXPECT_EQ(view.find_last("a")->text(), "a=3");
    EXPECT_EQ(view.find_last("a")->text().data(), query.data() + 8);
    EXPECT_EQ(view.find_last("ab")->value(), "5");
    EXPECT_EQ(view.find_last("b")->value(), "2");
    EXPECT_EQ(view.find_last("c"), view.end());
    EXPECT_EQ(view.find_last(""), view.end());
    EXPECT_EQ(params_view{}.find_last(""), params_view{}.end());

    const params_view insensitive = params_of("A=1&a=2&B=3", {.case_insensitive_keys = true});
    EXPECT_EQ(insensitive.find_last("A")->value(), "2");
    EXPECT_EQ(insensitive.find_last("b")->value(), "3");
    const params_view form = params_of("a+b=1&a%20b=2&a+b", {.plus_as_space = true});
    EXPECT_EQ(form.find_last("a b")->text(), "a+b");
    EXPECT_EQ(form.find_last("a+b"), form.end());
    const params_view empty_keys = params_of("&x&");
    EXPECT_EQ(empty_keys.find_last("")->text().data(), empty_keys.find_last("x")->text().data() + 2);
}

TEST(params_view, count_counts_decoded_keys) {
    const params_view view = params_of("a=1&b=2&a=3&a%62=4&ab=5&a");
    EXPECT_EQ(view.count("a"), 3U);
    EXPECT_EQ(view.count("ab"), 2U);
    EXPECT_EQ(view.count("c"), 0U);
    EXPECT_EQ(view.count(""), 0U);
    EXPECT_EQ(params_of("&").count(""), 2U);
    EXPECT_EQ(params_view{}.count(""), 0U);
    EXPECT_EQ(params_of("A=1&a=2", {.case_insensitive_keys = true}).count("a"), 2U);
    EXPECT_EQ(params_of("a=1;a=2", {.semicolon_separator = true}).count("a"), 2U);
    EXPECT_EQ(params_of("a=1;a=2").count("a"), 1U);
}

TEST(params_view, find_last_and_count_agree_with_forward_iteration) {
    for (const std::string& query : uripp_test::all_texts("ab=&", 6)) {
        const params_view view = params_of(query);
        for (const std::string_view key : {"", "a", "b", "ab"}) {
            SCOPED_TRACE(query + " key " + std::string{key});
            std::size_t matches = 0;
            auto last = view.end();
            for (auto it = view.begin(); it != view.end(); ++it) {
                if (it->decoded_key() == key) {
                    ++matches;
                    last = it;
                }
            }
            EXPECT_EQ(view.count(key), matches);
            EXPECT_EQ(view.find_last(key), last);
        }
    }
}

TEST(params_view, get_or_gives_the_decoded_value_of_the_first_match) {
    const params_view view = params_of("a=x%20y+z&a=2&k&e=&p=%41");
    EXPECT_EQ(view.get_or("a"), "x y+z");
    EXPECT_EQ(view.get_or("a", "fallback"), "x y+z");
    EXPECT_EQ(view.get_or("k", "fallback"), ""); // a key without a value
    EXPECT_EQ(view.get_or("e", "fallback"), ""); // an empty value
    EXPECT_EQ(view.get_or("p"), "A");
    EXPECT_EQ(view.get_or("absent"), "");
    EXPECT_EQ(view.get_or("absent", "%41+"), "%41+"); // the fallback is copied, not decoded
    EXPECT_EQ(params_view{}.get_or("a", "none"), "none");

    EXPECT_EQ(params_of("q=a+b", {.plus_as_space = true}).get_or("q"), "a b");
    EXPECT_EQ(params_of("Q=1&q=2", {.case_insensitive_keys = true}).get_or("q"), "1");
    EXPECT_EQ(params_of("a%62=1&ab=2").get_or("ab"), "1");
}

TEST(params_view, standard_algorithms_walk_backwards) {
    const params_view view = params_of("a=1&b=2&a=3&c");
    std::vector<std::string_view> reversed;
    for (const uripp::param_view param : view | std::views::reverse) {
        reversed.push_back(param.text());
    }
    EXPECT_EQ(reversed, (std::vector<std::string_view>{"c", "a=3", "b=2", "a=1"}));

    auto matches = view.find_all("a");
    EXPECT_EQ(matches.back().text(), "a=3");
    EXPECT_EQ(std::ranges::find_last(view, std::string_view{"b"}, &uripp::param_view::key).begin()->value(), "2");
}

TEST(params_view, splits_the_query_at_separators) {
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
