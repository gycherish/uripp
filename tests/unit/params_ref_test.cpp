#include "test_support.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

#include <array>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <list>
#include <map>
#include <memory_resource>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::params_ref;
using uripp::query_rules;
using uripp::result;
using uripp::uri;
using uripp_test::allocations_since;
using uripp_test::erased;
using uripp_test::index_of;
using uripp_test::nth;
using uripp_test::ok;
using uripp_test::ok_at;
using uripp_test::outcome;
using uripp_test::rejected;
using uripp_test::spare;
using uripp_test::tight;
using iterator = params_ref::iterator;

static_assert(std::ranges::bidirectional_range<params_ref>);
static_assert(std::ranges::common_range<params_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<params_ref>, uripp::params_view::iterator>);
static_assert(noexcept(std::declval<params_ref&>().unset(std::declval<iterator>())));
static_assert(noexcept(std::declval<params_ref&>().erase(std::declval<iterator>())));
static_assert(noexcept(std::declval<params_ref&>().erase(std::declval<iterator>(), std::declval<iterator>())));
static_assert(noexcept(std::declval<params_ref&>().erase(std::string_view{})));
static_assert(noexcept(std::declval<params_ref&>().clear()));

/// Whether set at a position takes `V` as the value: std::nullopt is not one, unset removes a value.
template <class V>
concept settable_at = requires(params_ref p, iterator pos, V value) { p.set(pos, value); };
static_assert(settable_at<std::string_view> && settable_at<const char*> && settable_at<std::string>);
static_assert(!settable_at<std::nullopt_t> && !settable_at<std::optional<std::string_view>>);

/// Whether append takes a braced pair as one parameter; it takes a braced list of pairs as a group.
template <class P>
concept appends_a_braced_pair = requires(P p) { p.append({"a", "1"}); };
template <class P>
concept appends_a_braced_group = requires(P p) { p.append({{"a", "1"}}); };
static_assert(!appends_a_braced_pair<params_ref> && appends_a_braced_group<params_ref>);

/// Whether every original group edit takes `R`.
template <class R>
concept raw_group_of = requires(params_ref p, iterator pos, R&& group) {
    { p.append(std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.insert(pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.replace(pos, pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.assign(std::forward<R>(group)) } -> std::same_as<result<void>>;
};

/// Whether every decoded group edit takes `R`.
template <class R>
concept decoded_group_of = requires(params_ref p, iterator pos, R&& group) {
    { p.append_decoded(std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.insert_decoded(pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.replace_decoded(pos, pos, std::forward<R>(group)) } -> std::same_as<result<iterator>>;
    { p.assign_decoded(std::forward<R>(group)) } -> std::same_as<result<void>>;
};

template <class R>
concept group_of = raw_group_of<R> && decoded_group_of<R>;

/// Whether some original group edit takes `R`.
template <class R>
concept some_raw_edit_takes = requires(params_ref p, R&& group) { p.append(std::forward<R>(group)); } ||
    requires(params_ref p, iterator pos, R&& group) { p.insert(pos, std::forward<R>(group)); } ||
    requires(params_ref p, iterator pos, R&& group) { p.replace(pos, pos, std::forward<R>(group)); } ||
    requires(params_ref p, R&& group) { p.assign(std::forward<R>(group)); };

/// Whether some decoded group edit takes `R`.
template <class R>
concept some_decoded_edit_takes = requires(params_ref p, R&& group) { p.append_decoded(std::forward<R>(group)); } ||
    requires(params_ref p, iterator pos, R&& group) { p.insert_decoded(pos, std::forward<R>(group)); } ||
    requires(params_ref p, iterator pos, R&& group) { p.replace_decoded(pos, pos, std::forward<R>(group)); } ||
    requires(params_ref p, R&& group) { p.assign_decoded(std::forward<R>(group)); };

template <class R>
concept no_edit_takes = !some_raw_edit_takes<R> && !some_decoded_edit_takes<R>;

static_assert(group_of<std::vector<std::pair<std::string, std::string>>>);
static_assert(group_of<const std::vector<std::pair<std::string, std::string>>&>);
static_assert(group_of<std::vector<std::pair<std::string_view, std::optional<std::string>>>&>);
static_assert(group_of<std::vector<std::pair<const char*, std::optional<const char*>>>>);
static_assert(group_of<std::vector<std::pair<char*, char*>>>);
static_assert(group_of<std::vector<std::pair<const std::string, std::string>>>);
static_assert(group_of<std::vector<std::pair<std::pmr::string, std::optional<std::pmr::string>>>>);
static_assert(group_of<std::array<std::pair<std::string_view, std::string_view>, 2>>);
static_assert(group_of<std::span<const std::pair<std::string, std::optional<std::string_view>>>>);
static_assert(group_of<std::initializer_list<std::pair<std::string, std::string>>>);
// A group of param_view is an original form.
static_assert(raw_group_of<std::vector<uripp::param_view>> && !some_decoded_edit_takes<std::vector<uripp::param_view>>);
static_assert(raw_group_of<std::span<const uripp::param_view>>);

static_assert(no_edit_takes<std::map<std::string, std::string>>);
static_assert(no_edit_takes<std::list<std::pair<std::string, std::string>>>);
static_assert(
    no_edit_takes<std::ranges::reverse_view<std::ranges::ref_view<std::vector<std::pair<std::string, std::string>>>>>);
static_assert(no_edit_takes<std::vector<std::tuple<std::string, std::string>>>);
static_assert(no_edit_takes<std::vector<std::pair<std::string, int>>>);
static_assert(no_edit_takes<std::vector<std::pair<std::optional<std::string>, std::string>>>);
static_assert(no_edit_takes<std::vector<std::pair<std::string, std::optional<std::optional<std::string>>>>>);
static_assert(no_edit_takes<std::vector<std::pair<std::string, std::nullopt_t>>>);
static_assert(no_edit_takes<std::vector<std::pair<std::wstring, std::wstring>>>);
static_assert(no_edit_takes<std::vector<std::pair<const std::string&, const std::string&>>>);
static_assert(no_edit_takes<std::vector<std::string>>);
static_assert(no_edit_takes<std::string>);

template <class Edit> auto edited(std::string_view text, const Edit& edit, const query_rules& rules = {}) -> outcome {
    return uripp_test::edited(text, [&rules](uri& value) -> params_ref { return value.params(rules); }, edit);
}

/// Whether the decoded key of `it` is `key` under `rules`.
auto key_is(const iterator& it, std::string_view key, const query_rules& rules) -> bool {
    std::string a = it->decoded_key();
    std::string b{key};
    if (rules.case_insensitive_keys) {
        for (char& c : a) {
            c = uripp::detail::ascii_to_lower(c);
        }
        for (char& c : b) {
            c = uripp::detail::ascii_to_lower(c);
        }
    }
    return a == b;
}

/// The last parameter whose key is `key`, after `from` when it is given; end() when there is none.
auto last_match(const params_ref& params, std::string_view key, const query_rules& rules,
    std::optional<iterator> from = std::nullopt) -> iterator {
    iterator found = params.end();
    bool after_from = !from.has_value();
    for (iterator it = params.begin(); it != params.end(); ++it) {
        if (after_from && key_is(it, key, rules)) {
            found = it;
        }
        if (from && it == *from) {
            after_from = true;
        }
    }
    return found;
}

/// erase(key) as erase(pos) of each match, from the last.
auto erase_one_by_one(params_ref& params, std::string_view key, const query_rules& rules) -> std::size_t {
    std::size_t count = 0;
    for (iterator it = last_match(params, key, rules); it != params.end(); it = last_match(params, key, rules)) {
        params.erase(it);
        ++count;
    }
    return count;
}

/// set(key, value) as the erasure of the other matches one by one from the last, then the replacement of the first.
auto set_one_by_one(
    params_ref& params, std::string_view key, std::optional<std::string_view> value, const query_rules& rules) -> void {
    const std::size_t first = index_of(params, params.find(key));
    for (iterator it = last_match(params, key, rules, nth(params, first)); it != params.end();
        it = last_match(params, key, rules, nth(params, first))) {
        params.erase(it);
    }
    const std::string key_text{nth(params, first)->key()};
    EXPECT_TRUE(params.replace(nth(params, first), key_text, value).has_value());
}

TEST(params_ref, reads_the_query_by_its_rules) {
    uri u = tight("http://h/?a=1&B=2;c=3&a=4");
    const params_ref params = u.params({.semicolon_separator = true, .case_insensitive_keys = true});
    EXPECT_EQ(params.size(), 4U);
    EXPECT_FALSE(params.empty());
    EXPECT_EQ(params[2].text(), "c=3");
    EXPECT_TRUE(params.contains("b"));
    EXPECT_EQ(params.find("b")->value(), "2");
    std::vector<std::string_view> values;
    for (const uripp::param_view p : params.find_all("A")) {
        values.push_back(p.value());
    }
    EXPECT_EQ(values, (std::vector<std::string_view>{"1", "4"}));
    EXPECT_EQ(params.to_vector()->size(), 4U);
    EXPECT_EQ(u.params().size(), 3U);
}

TEST(params_ref, find_last_count_and_get_or) {
    uri u = tight("?a=1&b=x+y&A=3&a");
    const params_ref params = u.params();
    EXPECT_EQ(index_of(params, params.find_last("a")), 3U);
    EXPECT_TRUE(params.find_last("z") == params.end());
    EXPECT_EQ(params.count("a"), 2U);
    EXPECT_EQ(params.count("z"), 0U);
    EXPECT_EQ(params.get_or("b"), "x+y");
    EXPECT_EQ(params.get_or("a", "none"), "1");
    EXPECT_EQ(params.get_or("z", "%41"), "%41");
    EXPECT_EQ(params.get_or("z"), "");
    const params_ref by_rules = u.params({.plus_as_space = true, .case_insensitive_keys = true});
    EXPECT_EQ(index_of(by_rules, by_rules.find_last("A")), 3U);
    EXPECT_EQ(by_rules.count("A"), 3U);
    EXPECT_EQ(by_rules.get_or("b"), "x y");
}

TEST(params_ref, reflects_changes_made_through_the_uri) {
    uri u = tight("http://h/?a=1&b=2");
    const params_ref params = u.params();
    ASSERT_TRUE(u.set_query("x").has_value());
    EXPECT_EQ(params.size(), 1U);
    u.remove_query();
    EXPECT_TRUE(params.empty());
}

TEST(params_ref, examples) {
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> result<iterator> { return p.append_decoded("q", "a b&c"); }),
        ok_at("http://h/?q=a%20b%26c", 0));
    EXPECT_EQ(edited("http://h/?a=1&b=2&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", "9"); }),
        ok_at("http://h/?a=9&b=2", 0));
    EXPECT_EQ(edited("http://h/?a=1", [](params_ref& p) -> result<iterator> { return p.append("flag", std::nullopt); }),
        ok_at("http://h/?a=1&flag", 1));
    EXPECT_EQ(
        edited("http://h/?a=1", [](params_ref& p) -> std::size_t { return p.erase("a"); }), erased("http://h/", 1));
    EXPECT_EQ(edited("http://h/?x=1", [](params_ref& p) -> result<iterator> { return p.append("k", "v&w"); }),
        rejected("http://h/?x=1", error::invalid_character));
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> result<iterator> { return p.append_decoded("q", "a b+c"); },
                  {.plus_as_space = true}),
        ok_at("http://h/?q=a+b%2Bc", 0));
}

TEST(params_ref, examples_of_the_rewrite_by_key) {
    EXPECT_EQ(edited("?b=2&a=1&a=3", [](params_ref& p) -> std::size_t { return p.erase("a"); }), erased("?b=2", 2));
    EXPECT_EQ(edited("?a&b&a", [](params_ref& p) -> std::size_t { return p.erase("a"); }), erased("?b", 2));
    EXPECT_EQ(
        edited("?x;a&y", [](params_ref& p) -> std::size_t { return p.erase("a"); }, {.semicolon_separator = true}),
        erased("?x;y", 1));
    EXPECT_EQ(edited("?b&a=1&a=2&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", "9"); }),
        ok_at("?b&a=9", 1));
}

TEST(params_ref, a_single_empty_parameter_cannot_be_written) {
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), "", std::nullopt); }),
        ok_at("?", 0));
    EXPECT_EQ(edited("", [](params_ref& p) -> result<iterator> { return p.append("", std::nullopt); }), ok_at("?", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append("", std::nullopt); }), ok_at("?", 0));
    EXPECT_EQ(edited("?&a", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }), ok_at("", 0));
}

TEST(params_ref, append_and_insert) {
    EXPECT_EQ(
        edited("/p#f", [](params_ref& p) -> result<iterator> { return p.append("a", "1"); }), ok_at("/p?a=1#f", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append("a", ""); }), ok_at("?a=", 0));
    EXPECT_EQ(edited("?a;b", [](params_ref& p) -> result<iterator> { return p.append("c", std::nullopt); }),
        ok_at("?a;b&c", 1));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(nth(p, 1), "b", std::nullopt); }),
        ok_at("?a&b&c", 1));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(p.begin(), "x", "=y"); }),
        ok_at("?x==y&a&c", 0));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(p.end(), "d", "4"); }),
        ok_at("?a&c&d=4", 2));
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<iterator> { return p.insert_decoded(p.begin(), "k", "v w"); }),
        ok_at("?k=v%20w&a", 0));
}

TEST(params_ref, original_forms_are_validated) {
    const auto append = [](std::string_view key, std::optional<std::string_view> value) -> auto {
        return [key, value](params_ref& p) -> result<iterator> { return p.append(key, value); };
    };
    EXPECT_EQ(edited("?x", append("a=b", std::nullopt)), rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("a&b", "c")), rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("a", "b#c")), rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("%zz", std::nullopt)), rejected("?x", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?x", append("a", "%z")), rejected("?x", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?x", append("a", "b=c")), ok_at("?x&a=b=c", 1));
    EXPECT_EQ(edited("?x", append("a;b", "c;d")), ok_at("?x&a;b=c;d", 1));
    EXPECT_EQ(
        edited("?x", append("a;b", "c"), {.semicolon_separator = true}), rejected("?x", error::invalid_character));
    EXPECT_EQ(
        edited("?x", append("a", "c;d"), {.semicolon_separator = true}), rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.set("a", "b&c"); }),
        rejected("?x", error::invalid_character));
}

TEST(params_ref, decoded_forms_are_encoded_by_the_rules) {
    const auto append = [](std::string_view key, std::string_view value) -> auto {
        return [key, value](params_ref& p) -> result<iterator> { return p.append_decoded(key, value); };
    };
    EXPECT_EQ(edited("?", append("a=b&c+d;e", "x y=%")), ok_at("?a%3Db%26c%2Bd;e=x%20y%3D%25", 0));
    EXPECT_EQ(edited("?", append("a;b", "c d"), {.semicolon_separator = true}), ok_at("?a%3Bb=c%20d", 0));
    EXPECT_EQ(edited("?", append("a b", "c+d"), {.plus_as_space = true}), ok_at("?a+b=c%2Bd", 0));
    uri u = tight("?");
    ASSERT_TRUE(u.params({.plus_as_space = true}).append_decoded("a b", "c+d &=").has_value());
    EXPECT_EQ(u.params({.plus_as_space = true})[0].decoded_key(), "a b");
    EXPECT_EQ(u.params({.plus_as_space = true})[0].decoded_value(), "c+d &=");
}

TEST(params_ref, replace) {
    EXPECT_EQ(edited("?a=1&b", [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), "x", "2"); }),
        ok_at("?x=2&b", 0));
    EXPECT_EQ(edited("?a&b",
                  [](params_ref& p) -> result<iterator> { return p.replace_decoded(nth(p, 1), "y z", std::nullopt); }),
        ok_at("?a&y%20z", 1));
    EXPECT_EQ(edited("?a;b#f", [](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), "c", ""); },
                  {.semicolon_separator = true}),
        ok_at("?a;c=#f", 1));
}

TEST(params_ref, erase_at_a_position) {
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }), ok_at("?a&c", 1));
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 2)); }), ok_at("?a&b", 2));
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), ok_at("?b&c", 0));
    EXPECT_EQ(edited("/p?a#f", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), ok_at("/p#f", 0));
    EXPECT_EQ(edited("?a&", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), ok_at("", 0));
    EXPECT_EQ(
        edited("?a;b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }, {.semicolon_separator = true}),
        ok_at("?a;c", 1));
}

TEST(params_ref, erase_by_key_is_erase_at_each_match_from_the_last) {
    const std::vector<std::pair<std::string_view, std::string_view>> cases{{"?b&a&a", "a"}, {"?a&b&a&a", "a"},
        {"?a&a", "a"}, {"?a", "a"}, {"?&a", "a"}, {"?a&", "a"}, {"?a&&a&", ""}, {"?a&&a&", "a"}, {"?a=1&b=2&a=3", "a"},
        {"?b=2&a=1&a=3", "a"}, {"?a=1&b=2&a=3#f", "a"}, {"?x", "a"}, {"", "a"}, {"?", ""}, {"?a%62=1&ab=2&x", "ab"},
        {"?=1&=2&x", ""}, {"?a&b#f", "a"}, {"?a=1&a=2", "a=1"}, {"?x;a&a;b", "a"}, {"?a;a&a;b;a", "a"}, {"?a;b", "a"},
        {"?b;a", "a"}};
    const std::vector<query_rules> rules_list{
        {}, {.semicolon_separator = true}, {.plus_as_space = true}, {.case_insensitive_keys = true}};
    for (const query_rules& rules : rules_list) {
        for (const auto& [text, key] : cases) {
            SCOPED_TRACE(std::string{text} + " " + std::string{key});
            uri expected = tight(text);
            params_ref expected_params = expected.params(rules);
            const std::size_t count = erase_one_by_one(expected_params, key, rules);
            EXPECT_EQ(edited(
                          text, [key](params_ref& p) -> std::size_t { return p.erase(key); }, rules),
                erased(std::string{expected.text()}, count));
        }
    }
    EXPECT_EQ(edited("?A=1&a=2&B", [](params_ref& p) -> std::size_t { return p.erase("a"); },
                  {.case_insensitive_keys = true}),
        erased("?B", 2));
    EXPECT_EQ(edited("?a+b=1&a%20b=2&c", [](params_ref& p) -> std::size_t { return p.erase("a b"); },
                  {.plus_as_space = true}),
        erased("?c", 2));
}

TEST(params_ref, set_is_erase_of_the_other_matches_and_replace_of_the_first) {
    const std::vector<std::string_view> texts{"?b&a&a", "?a&b&a&a", "?a&a", "?a", "?&a", "?a&", "?a=1&b=2&a=3",
        "?b=2&a=1&a=3#f", "?A=1&a=2&B", "?a%61&aa=1", "?x;a=1&y;a"};
    const std::vector<std::optional<std::string_view>> values{std::nullopt, "", "9", "long-value-%41"};
    const std::vector<query_rules> rules_list{{}, {.semicolon_separator = true}, {.case_insensitive_keys = true}};
    for (const query_rules& rules : rules_list) {
        for (const std::string_view text : texts) {
            for (const std::string_view key : {"a", "aa"}) {
                for (const std::optional<std::string_view>& value : values) {
                    SCOPED_TRACE(std::string{text} + " " + std::string{key} + " " + std::string{value.value_or("-")});
                    uri expected = tight(text);
                    params_ref expected_params = expected.params(rules);
                    if (!expected_params.contains(key)) {
                        continue;
                    }
                    set_one_by_one(expected_params, key, value, rules);
                    const std::size_t index = index_of(expected_params, expected_params.find(key));
                    EXPECT_EQ(
                        edited(
                            text, [key, value](params_ref& p) -> result<iterator> { return p.set(key, value); }, rules),
                        ok_at(std::string{expected.text()}, index));
                }
            }
        }
    }
}

TEST(params_ref, set_without_a_match_appends_with_the_key_encoded) {
    EXPECT_EQ(
        edited("?b=1", [](params_ref& p) -> result<iterator> { return p.set("a b", "2"); }), ok_at("?b=1&a%20b=2", 1));
    EXPECT_EQ(edited("", [](params_ref& p) -> result<iterator> { return p.set("a", std::nullopt); }), ok_at("?a", 0));
    EXPECT_EQ(edited("?b=1", [](params_ref& p) -> result<iterator> { return p.set_decoded("a", "x&y"); }),
        ok_at("?b=1&a=x%26y", 1));
    // The key text of the first match stays.
    EXPECT_EQ(edited("?%61=1&a=2", [](params_ref& p) -> result<iterator> { return p.set_decoded("a", "x y"); }),
        ok_at("?%61=x%20y", 0));
}

TEST(params_ref, the_key_and_the_value_may_refer_to_the_value_itself) {
    EXPECT_EQ(edited("?a=1&b=2&a=3", [](params_ref& p) -> std::size_t { return p.erase(p.begin()->key()); }),
        erased("?b=2", 2));
    EXPECT_EQ(edited("?a=1&b=2&a=3", [](params_ref& p) -> std::size_t { return p.erase(nth(p, 2)->key()); }),
        erased("?b=2", 2));
    // The decoded key "x&y" of the first parameter is also the text of the next two with their separator, which
    // the erasing moves over.
    EXPECT_EQ(edited("?x%26y=1&x&y=2&b",
                  [](params_ref& p) -> std::size_t {
                      // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the query is 15 bytes long
                      const std::string_view query{p.begin()->text().data(), 15};
                      return p.erase(query.substr(8, 3));
                  }),
        erased("?x&y=2&b", 1));
    EXPECT_EQ(edited("?a=1&b=2&a=3", [](params_ref& p) -> result<iterator> { return p.set(p.begin()->key(), "9"); }),
        ok_at("?a=9&b=2", 0));
    EXPECT_EQ(edited("?a=1&b=22&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", nth(p, 1)->value()); }),
        ok_at("?a=22&b=22", 0));
    EXPECT_EQ(edited("?a=1&b=2", [](params_ref& p) -> result<iterator> { return p.append("c", p.begin()->text()); }),
        ok_at("?a=1&b=2&c=a=1", 2));
}

TEST(params_ref, clear_removes_the_query) {
    EXPECT_EQ(edited("http://h/?a&b#f", [](params_ref& p) -> void { p.clear(); }), ok("http://h/#f"));
    EXPECT_EQ(edited("http://h/?", [](params_ref& p) -> void { p.clear(); }), ok("http://h/"));
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> void { p.clear(); }), ok("http://h/"));
}

TEST(params_ref, erasing_never_allocates) {
    uri u = tight("https://example.com/?one=1&two=2&one=3&three=3&four=4#fragment");
    params_ref params = u.params();
    const allocations_since counter;
    EXPECT_EQ(params.erase("one"), 2U);
    params.erase(params.begin());
    EXPECT_EQ(params.erase(params.begin()->key()), 1U);
    params.clear();
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/#fragment");
}

TEST(params_ref, setting_within_the_capacity_does_not_allocate) {
    uri u = spare("https://example.com/?one=1&two=2&one=3&three=3#fragment");
    params_ref params = u.params();
    const allocations_since counter;
    ASSERT_TRUE(params.set("one", "a-longer-value").has_value());
    ASSERT_TRUE(params.set_decoded("two", "x y").has_value());
    ASSERT_TRUE(params.append("four", "4").has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/?one=a-longer-value&two=x%20y&three=3&four=4#fragment");
}

TEST(params_ref, setting_beyond_the_capacity_allocates_once) {
    uri u = tight("https://example.com/?one=1&two=2&one=3#fragment");
    params_ref params = u.params();
    const allocations_since counter;
    ASSERT_TRUE(params.set("one", "a-much-longer-value-than-before").has_value());
    EXPECT_EQ(counter.large(), 1U);
    EXPECT_EQ(u.text(), "https://example.com/?one=a-much-longer-value-than-before&two=2#fragment");
}

TEST(params_ref, examples_of_group_and_position_edits) {
    EXPECT_EQ(edited("http://h/?a=1",
                  [](params_ref& p) -> result<iterator> { return p.append({{"b", "2"}, {"c", std::nullopt}}); }),
        ok_at("http://h/?a=1&b=2&c", 1));
    EXPECT_EQ(edited("http://h/?a=1&b=2&c=3",
                  [](params_ref& p) -> iterator { return p.erase(std::ranges::next(p.begin()), p.end()); }),
        ok_at("http://h/?a=1", 1));
    EXPECT_EQ(edited("http://h/?a=1&b=2",
                  [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), p.end(), {{"x", ""}}); }),
        ok_at("http://h/?x=", 0));
    EXPECT_EQ(edited("http://h/?first=John&last=Doe", [](params_ref& p) -> iterator { return p.unset(p.begin()); }),
        ok_at("http://h/?first&last=Doe", 0));
    EXPECT_EQ(edited("http://h/?a&b=2", [](params_ref& p) -> result<iterator> { return p.set(p.begin(), "1"); }),
        ok_at("http://h/?a=1&b=2", 0));
}

TEST(params_ref, unset) {
    EXPECT_EQ(edited("?=1", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?", 0));
    EXPECT_EQ(edited("?a", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?a", 0));
    EXPECT_EQ(edited("?a=", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?a", 0));
    EXPECT_EQ(
        edited("?a=1=2&b=3#f", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?a&b=3#f", 0));
    EXPECT_EQ(edited("?a=1&b=2", [](params_ref& p) -> iterator { return p.unset(nth(p, 1)); }), ok_at("?a=1&b", 1));
    EXPECT_EQ(edited("?%61=1", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?%61", 0));
    EXPECT_EQ(
        edited("?a=1;b=2", [](params_ref& p) -> iterator { return p.unset(nth(p, 1)); }, {.semicolon_separator = true}),
        ok_at("?a=1;b", 1));
    EXPECT_EQ(edited("?a=1;b=2", [](params_ref& p) -> iterator { return p.unset(p.begin()); }), ok_at("?a", 0));
}

TEST(params_ref, set_at_a_position) {
    const auto set = [](std::size_t i, std::string_view value) -> auto {
        return [i, value](params_ref& p) -> result<iterator> { return p.set(nth(p, i), value); };
    };
    EXPECT_EQ(edited("?a", set(0, "")), ok_at("?a=", 0));
    EXPECT_EQ(edited("?a=1&b=2#f", set(1, "x=y")), ok_at("?a=1&b=x=y#f", 1));
    EXPECT_EQ(edited("?%61=1&b", set(0, "%41")), ok_at("?%61=%41&b", 0));
    EXPECT_EQ(edited("?&a", set(0, "1")), ok_at("?=1&a", 0));
    EXPECT_EQ(edited("?a&", set(1, "1")), ok_at("?a&=1", 1));
    EXPECT_EQ(edited("?a;b", set(1, "1"), {.semicolon_separator = true}), ok_at("?a;b=1", 1));
    EXPECT_EQ(edited("?a=1&b", set(1, "x y")), rejected("?a=1&b", error::invalid_character));
    EXPECT_EQ(edited("?a=1&b", set(1, "x&y")), rejected("?a=1&b", error::invalid_character));
    EXPECT_EQ(edited("?a=1&b", set(1, "%zz")), rejected("?a=1&b", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?a&b", set(1, "x;y"), {.semicolon_separator = true}), rejected("?a&b", error::invalid_character));

    const auto set_decoded = [](std::size_t i, std::string_view value) -> auto {
        return [i, value](params_ref& p) -> result<iterator> { return p.set_decoded(nth(p, i), value); };
    };
    EXPECT_EQ(edited("?a=1&b", set_decoded(0, "x&y z=%")), ok_at("?a=x%26y%20z%3D%25&b", 0));
    EXPECT_EQ(edited("?a", set_decoded(0, "x y+"), {.plus_as_space = true}), ok_at("?a=x+y%2B", 0));
    EXPECT_EQ(edited("?a&b", set_decoded(1, "x;y"), {.semicolon_separator = true}), ok_at("?a&b=x%3By", 1));
    EXPECT_EQ(edited("?a&b", set_decoded(1, "")), ok_at("?a&b=", 1));
}

TEST(params_ref, the_value_set_at_a_position_may_refer_to_the_value_itself) {
    EXPECT_EQ(
        edited("?a=1&b=22", [](params_ref& p) -> result<iterator> { return p.set(p.begin(), nth(p, 1)->value()); }),
        ok_at("?a=22&b=22", 0));
    EXPECT_EQ(
        edited("?a=1&b=22", [](params_ref& p) -> result<iterator> { return p.set(nth(p, 1), p.begin()->text()); }),
        ok_at("?a=1&b=a=1", 1));
    EXPECT_EQ(edited("?a=x%20y",
                  [](params_ref& p) -> result<iterator> { return p.set_decoded(p.begin(), p.begin()->value()); }),
        ok_at("?a=x%2520y", 0));
}

TEST(params_ref, erase_a_range) {
    EXPECT_EQ(
        edited("?a&b&c&d", [](params_ref& p) -> iterator { return p.erase(nth(p, 1), nth(p, 3)); }), ok_at("?a&d", 1));
    EXPECT_EQ(
        edited("?a&b&c&d", [](params_ref& p) -> iterator { return p.erase(p.begin(), nth(p, 2)); }), ok_at("?c&d", 0));
    EXPECT_EQ(
        edited("?a&b&c&d", [](params_ref& p) -> iterator { return p.erase(nth(p, 2), p.end()); }), ok_at("?a&b", 2));
    EXPECT_EQ(
        edited("/p?a&b#f", [](params_ref& p) -> iterator { return p.erase(p.begin(), p.end()); }), ok_at("/p#f", 0));
    EXPECT_EQ(edited("?a&", [](params_ref& p) -> iterator { return p.erase(p.begin(), nth(p, 1)); }), ok_at("", 0));
    EXPECT_EQ(edited("?a&", [](params_ref& p) -> iterator { return p.erase(nth(p, 1), p.end()); }), ok_at("?a", 1));
    // An empty range changes nothing.
    EXPECT_EQ(edited("?a=1", [](params_ref& p) -> iterator { return p.erase(p.end(), p.end()); }), ok_at("?a=1", 1));
    EXPECT_EQ(
        edited("?a=1", [](params_ref& p) -> iterator { return p.erase(p.begin(), p.begin()); }), ok_at("?a=1", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> iterator { return p.erase(p.begin(), p.end()); }), ok_at("?", 0));
    EXPECT_EQ(edited("?a&", [](params_ref& p) -> iterator { return p.erase(p.end(), p.end()); }), ok_at("?a&", 2));
}

TEST(params_ref, erase_of_a_range_is_erase_at_its_first_parameter_repeated) {
    std::vector<std::string> texts;
    for (const std::string& query : uripp_test::all_texts("a&;=", 4)) {
        texts.push_back("?" + query);
        texts.push_back("/p?" + query + "#f");
    }
    for (const query_rules& rules : {query_rules{}, query_rules{.semicolon_separator = true}}) {
        for (const std::string& text : texts) {
            const std::size_t k = tight(text).params(rules).size();
            for (std::size_t i = 0; i <= k; ++i) {
                for (std::size_t j = i; j <= k; ++j) {
                    SCOPED_TRACE(text + " " + std::to_string(i) + " " + std::to_string(j));
                    uri expected = tight(text);
                    params_ref expected_params = expected.params(rules);
                    std::size_t at = j;
                    // An erasure that leaves the query empty removes it, with a last empty parameter.
                    for (std::size_t n = i; n < j && i < expected_params.size(); ++n) {
                        at = index_of(expected_params, expected_params.erase(nth(expected_params, i)));
                    }
                    EXPECT_EQ(
                        edited(
                            text, [i, j](params_ref& p) -> iterator { return p.erase(nth(p, i), nth(p, j)); }, rules),
                        ok_at(std::string{expected.text()}, at));
                }
            }
        }
    }
}

TEST(params_ref, group_edits) {
    EXPECT_EQ(
        edited("?a&d",
            [](params_ref& p) -> result<iterator> { return p.insert(nth(p, 1), {{"b", "2"}, {"c", std::nullopt}}); }),
        ok_at("?a&b=2&c&d", 1));
    EXPECT_EQ(edited("/p#f", [](params_ref& p) -> result<iterator> { return p.append({{"a", ""}, {"b", "1"}}); }),
        ok_at("/p?a=&b=1#f", 0));
    EXPECT_EQ(
        edited("?", [](params_ref& p) -> result<iterator> { return p.insert(p.begin(), {{"a", "1"}, {"b", "2"}}); }),
        ok_at("?a=1&b=2", 0));
    EXPECT_EQ(edited("?a&b&c",
                  [](params_ref& p) -> result<iterator> {
                      return p.replace(nth(p, 1), nth(p, 2), {{"x", "1"}, {"y", "2"}});
                  }),
        ok_at("?a&x=1&y=2&c", 1));
    EXPECT_EQ(edited("?a;b", [](params_ref& p) -> result<iterator> { return p.append({{"c", "1"}, {"d", "2"}}); },
                  {.semicolon_separator = true}),
        ok_at("?a;b&c=1&d=2", 2));
    EXPECT_EQ(edited("?a&b#f", [](params_ref& p) -> result<void> { return p.assign({{"x", "1"}}); }), ok("?x=1#f"));
    EXPECT_EQ(edited("/p", [](params_ref& p) -> result<void> { return p.assign({{"x", std::nullopt}, {"", ""}}); }),
        ok("/p?x&="));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append_decoded({{"a b", "c&d=e"}}); }),
        ok_at("?a%20b=c%26d%3De", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append_decoded({{"a b", "c+d"}}); },
                  {.plus_as_space = true}),
        ok_at("?a+b=c%2Bd", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append_decoded({{"a;b", "c;d"}}); },
                  {.semicolon_separator = true}),
        ok_at("?a%3Bb=c%3Bd", 0));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<void> { return p.assign_decoded({{"%", std::nullopt}}); }),
        ok("?%25"));
    EXPECT_EQ(
        edited("?a&b",
            [](params_ref& p) -> result<iterator> { return p.replace_decoded(p.begin(), p.end(), {{"=", "&"}}); }),
        ok_at("?%3D=%26", 0));
}

TEST(params_ref, a_group_with_an_invalid_parameter_fails_with_its_error) {
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.append({{"a=b", "1"}}); }),
        rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.append({{"a", "x"}, {"b", "%zz"}}); }),
        rejected("?x", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.append({{"a b", "1"}, {"%zz", "1"}}); }),
        rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<void> { return p.assign({{"a", "1#"}}); }),
        rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.append({{"a;b", "1"}}); },
                  {.semicolon_separator = true}),
        rejected("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.append({{"a", "b=c"}, {"d;e", "f;g"}}); }),
        ok_at("?x&a=b=c&d;e=f;g", 1));
}

TEST(params_ref, a_query_is_removed_only_by_erasing) {
    const std::vector<std::pair<std::string, std::string>> none;
    EXPECT_EQ(
        edited("/p?a&b#f", [&none](params_ref& p) -> result<iterator> { return p.replace(p.begin(), p.end(), none); }),
        ok_at("/p#f", 0));
    EXPECT_EQ(edited("/p?a#f", [](params_ref& p) -> result<void> { return p.assign({}); }), ok("/p#f"));
    EXPECT_EQ(edited("/p?#f", [](params_ref& p) -> result<void> { return p.assign_decoded({}); }), ok("/p#f"));
    EXPECT_EQ(edited("/p", [](params_ref& p) -> result<void> { return p.assign({}); }), ok("/p"));
    // An edit that is no erasure keeps the '?', even when it leaves no parameter.
    EXPECT_EQ(
        edited("?a&b",
            [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), p.end(), {{"", std::nullopt}}); }),
        ok_at("?", 0));
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<void> { return p.assign({{"", std::nullopt}}); }), ok("?"));
    EXPECT_EQ(
        edited("", [](params_ref& p) -> result<iterator> { return p.append({{"", std::nullopt}}); }), ok_at("?", 0));
}

TEST(params_ref, an_empty_group_or_range) {
    const std::vector<std::pair<std::string, std::string>> none;
    EXPECT_EQ(edited("", [&none](params_ref& p) -> result<iterator> { return p.append(none); }), ok_at("", 0));
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<iterator> { return p.append_decoded({}); }), ok_at("?a", 1));
    EXPECT_EQ(edited("?a&b", [&none](params_ref& p) -> result<iterator> { return p.insert(nth(p, 1), none); }),
        ok_at("?a&b", 1));
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), nth(p, 2), {}); }),
        ok_at("?a&c", 1));
    EXPECT_EQ(
        edited("?a&b", [&none](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), nth(p, 1), none); }),
        ok_at("?a&b", 1));
    EXPECT_EQ(edited("?a&b", [](params_ref& p) -> result<iterator> { return p.replace(p.end(), p.end(), {}); }),
        ok_at("?a&b", 2));
    EXPECT_EQ(
        edited("?a&b", [](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), nth(p, 1), {{"x", "1"}}); }),
        ok_at("?a&x=1&b", 1));
    EXPECT_EQ(
        edited("?a&", [](params_ref& p) -> result<iterator> { return p.replace(p.end(), p.end(), {{"x", "1"}}); }),
        ok_at("?a&&x=1", 2));
    EXPECT_EQ(
        edited("?a&", [](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), p.end(), {{"x", "1"}}); }),
        ok_at("?a&x=1", 1));
}

TEST(params_ref, a_group_is_any_contiguous_range_of_pairs) {
    std::string a = "a";
    std::string one = "1";
    const std::vector<std::pair<std::string, std::string>> strings{{"a", "1"}, {"b", ""}};
    const std::vector<std::pair<std::string_view, std::optional<std::string>>> optionals{
        {"a", "1"}, {"b", std::nullopt}};
    const std::vector<std::pair<const char*, std::optional<const char*>>> pointers{{"a", "1"}, {"b", std::nullopt}};
    const std::vector<std::pair<char*, char*>> mutable_pointers{{a.data(), one.data()}};
    const std::array<std::pair<std::string_view, std::string_view>, 2> array{{{"a", "1"}, {"b", ""}}};
    const std::span<const std::pair<std::string, std::string>> span{strings};
    const std::vector<std::pair<std::pmr::string, std::optional<std::pmr::string>>> pmr_strings{
        {"a", "1"}, {"b", std::nullopt}};
    const std::initializer_list<std::pair<std::string, std::string>> list{{"a", "1"}, {"b", ""}};
    const std::map<std::string, std::string> map{{"b", ""}, {"a", "1"}};
    const auto appends = [](const auto& group) -> outcome {
        return edited("?x", [&group](params_ref& p) -> result<iterator> { return p.append(group); });
    };
    EXPECT_EQ(appends(strings), ok_at("?x&a=1&b=", 1));
    EXPECT_EQ(appends(optionals), ok_at("?x&a=1&b", 1));
    EXPECT_EQ(appends(pointers), ok_at("?x&a=1&b", 1));
    EXPECT_EQ(appends(mutable_pointers), ok_at("?x&a=1", 1));
    EXPECT_EQ(appends(array), ok_at("?x&a=1&b=", 1));
    EXPECT_EQ(appends(span), ok_at("?x&a=1&b=", 1));
    EXPECT_EQ(appends(pmr_strings), ok_at("?x&a=1&b", 1));
    EXPECT_EQ(appends(list), ok_at("?x&a=1&b=", 1));
    EXPECT_EQ(appends(map | std::ranges::to<std::vector>()), ok_at("?x&a=1&b=", 1));
    EXPECT_EQ(edited("?x",
                  [](params_ref& p) -> result<iterator> {
                      return p.append_decoded(std::vector<std::pair<std::string, std::string>>{{"k", "v w"}});
                  }),
        ok_at("?x&k=v%20w", 1));

    // The parameters of another query, in their original form.
    const uri source = tight("?a=1&b&c=x%20y");
    EXPECT_EQ(appends(source.params() | std::ranges::to<std::vector>()), ok_at("?x&a=1&b&c=x%20y", 1));
    EXPECT_EQ(appends(*source.params().to_vector()), ok_at("?x&a=1&b&c=x%20y", 1));
}

TEST(params_ref, a_group_may_refer_to_the_value_itself) {
    EXPECT_EQ(edited("?a=1&b=2", [](params_ref& p) -> result<iterator> { return p.append(*p.to_vector()); }),
        ok_at("?a=1&b=2&a=1&b=2", 2));
    EXPECT_EQ(edited("?a=1&b=2",
                  [](params_ref& p) -> result<iterator> {
                      const std::vector<uripp::param_view> own{p[1], p[0]};
                      return p.replace(p.begin(), p.end(), own);
                  }),
        ok_at("?b=2&a=1", 0));
    EXPECT_EQ(
        edited("?a=1&bb=22", [](params_ref& p) -> result<void> { return p.assign({{p[1].key(), p[0].value()}}); }),
        ok("?bb=1"));
    EXPECT_EQ(edited("?a=x%20y",
                  [](params_ref& p) -> result<iterator> {
                      return p.insert_decoded(p.begin(), {{p[0].value(), std::nullopt}});
                  }),
        ok_at("?x%2520y&a=x%20y", 0));
}

TEST(params_ref, a_pointer_to_the_nul_after_the_text_is_an_empty_value) {
    // The NUL that ends the text of the value also ends the element, so a value that grows in place must not overwrite
    // it before the element is read again.
    std::array<uri, 2> values{tight("/p?"), spare("/p?")};
    for (uri& u : values) {
        params_ref params = u.params();
        const std::vector<std::pair<const char*, const char*>> group{{"k", u.c_str() + u.text().size()}, {"z", "1"}};
        ASSERT_TRUE(params.insert(params.begin(), group).has_value());
        EXPECT_EQ(u.text(), "/p?k=&z=1");
        EXPECT_TRUE(uripp_test::consistent(u));
    }
}

TEST(params_ref, group_and_position_edits_allocate_only_beyond_the_capacity_or_when_they_refer_to_the_value) {
    uri u = spare("https://example.com/?a=1&b=2#fragment");
    params_ref params = u.params();
    const std::vector<std::pair<std::string, std::optional<std::string>>> group{{"one", "1"}, {"two", std::nullopt}};
    const allocations_since counter;
    ASSERT_TRUE(params.append(group).has_value());
    ASSERT_TRUE(params.insert(params.begin(), {{"zero", "0"}}).has_value());
    ASSERT_TRUE(params.replace(params.begin(), std::next(params.begin()), group).has_value());
    ASSERT_TRUE(params.set(params.begin(), "x").has_value());
    params.unset(params.begin());
    params.erase(params.begin(), std::next(params.begin(), 2));
    ASSERT_TRUE(params.assign_decoded(group).has_value());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/?one=1&two#fragment");

    const std::vector<uripp::param_view> own = *params.to_vector();
    const allocations_since aliasing;
    ASSERT_TRUE(params.append(own).has_value());
    EXPECT_EQ(aliasing.large(), 1U);
    EXPECT_EQ(u.text(), "https://example.com/?one=1&two&one=1&two#fragment");

    uri v = tight("https://example.com/?a=1#fragment");
    const std::vector<std::pair<std::string_view, std::string_view>> longer{{"a-long-key", "a-long-value"}};
    ASSERT_LT(v.capacity(), v.text().size() + 24);
    const allocations_since growth;
    ASSERT_TRUE(v.params().append(longer).has_value());
    EXPECT_EQ(growth.large(), 1U);
    EXPECT_EQ(v.text(), "https://example.com/?a=1&a-long-key=a-long-value#fragment");
}

TEST(params_ref, unset_and_erasing_a_range_never_allocate) {
    uri u = tight("https://example.com/?one=1&two=2&three=3&four=4#fragment");
    params_ref params = u.params();
    const allocations_since counter;
    params.unset(params.begin());
    params.erase(std::next(params.begin()), std::next(params.begin(), 3));
    params.unset(params.begin());
    params.erase(params.begin(), params.end());
    EXPECT_EQ(counter.all(), 0U);
    EXPECT_EQ(u.text(), "https://example.com/#fragment");
}

TEST(params_ref, random_edits_write_what_they_write_and_keep_the_rest) {
    for (const std::string& input : uripp_test::edit_inputs(true, 3000)) {
        ASSERT_EQ(uripp_test::edit_mismatch(input), std::nullopt);
    }
}

} // namespace
