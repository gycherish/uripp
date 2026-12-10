#include "test_support.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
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

static_assert(std::ranges::forward_range<params_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<params_ref>, uripp::params_view::iterator>);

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

} // namespace
