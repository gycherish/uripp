#include "test_support.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"

#include <gtest/gtest.h>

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
using uripp::params_ref;
using uripp::query_rules;
using uripp::result;
using uripp::uri;
using uripp_test::allocations_since;
using uripp_test::consistent;
using uripp_test::spare;
using uripp_test::tight;
using iterator = params_ref::iterator;

static_assert(std::ranges::forward_range<params_ref>);
static_assert(std::is_same_v<std::ranges::iterator_t<params_ref>, uripp::params_view::iterator>);

/// What an edit of the parameters leaves: the text, the error, the index of the parameter its iterator points to
/// (the number of parameters for end()), and the count that erase(key) returns.
struct outcome {
    std::string text;
    std::optional<error> failed;
    std::optional<std::size_t> at;

    friend auto operator==(const outcome& a, const outcome& b) -> bool = default;

    friend auto operator<<(std::ostream& os, const outcome& o) -> std::ostream& {
        os << '"' << o.text << '"';
        if (o.failed) {
            os << " error " << static_cast<int>(*o.failed);
        }
        if (o.at) {
            os << " at " << *o.at;
        }
        return os;
    }
};

auto index_of(const params_ref& params, iterator it) -> std::size_t {
    std::size_t i = 0;
    for (iterator x = params.begin(); x != it && x != params.end(); ++x) {
        ++i;
    }
    return i;
}

/// Runs `edit` on the parameters, by `rules`, of the value of `text`, once without and once with capacity to spare;
/// both must end alike, keep the invariant, and leave the value unchanged on failure. A count that the edit returns
/// goes to `at`.
template <class Edit> auto edited(std::string_view text, const Edit& edit, const query_rules& rules = {}) -> outcome {
    const auto run = [&edit, &rules](uri value) -> outcome {
        const uri before = value;
        params_ref params = value.params(rules);
        outcome o;
        using result_type = std::invoke_result_t<const Edit&, params_ref&>;
        if constexpr (std::is_same_v<result_type, iterator>) {
            o.at = index_of(params, edit(params));
        } else if constexpr (std::is_same_v<result_type, std::size_t>) {
            o.at = edit(params);
        } else if constexpr (std::is_same_v<result_type, result<iterator>>) {
            const result<iterator> r = edit(params);
            if (r) {
                o.at = index_of(params, *r);
            } else {
                o.failed = r.error();
            }
        } else {
            edit(params);
        }
        o.text = value.text();
        EXPECT_TRUE(consistent(value)) << value.text();
        if (o.failed) {
            EXPECT_EQ(value, before);
        }
        return o;
    };
    const outcome a = run(tight(text));
    const outcome b = run(spare(text));
    EXPECT_EQ(a, b) << text;
    return b;
}

auto at(std::string text, std::size_t index) -> outcome {
    return outcome{.text = std::move(text), .failed = std::nullopt, .at = index};
}

auto plain(std::string text) -> outcome { return outcome{.text = std::move(text), .failed = std::nullopt, .at = {}}; }

auto failed(std::string text, error e) -> outcome {
    return outcome{.text = std::move(text), .failed = e, .at = std::nullopt};
}

auto nth(const params_ref& params, std::size_t i) -> iterator {
    return std::next(params.begin(), static_cast<std::iter_difference_t<iterator>>(i));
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

/// erase(key) done as the design defines it: erase(pos) of each match, from the last.
auto erase_one_by_one(params_ref& params, std::string_view key, const query_rules& rules) -> std::size_t {
    std::size_t count = 0;
    for (iterator it = last_match(params, key, rules); it != params.end(); it = last_match(params, key, rules)) {
        params.erase(it);
        ++count;
    }
    return count;
}

/// set(key, value) done as the design defines it: the other matches erased one by one from the last, then the value
/// of the first replaced.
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

// Reading (design section 7.2)

TEST(params_ref, reads_the_current_query_by_its_rules) {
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
    // It holds no data: a change made elsewhere shows.
    ASSERT_TRUE(u.set_query("x").has_value());
    EXPECT_EQ(params.size(), 1U);
    u.remove_query();
    EXPECT_TRUE(params.empty());
}

// Editing (design sections 7.3 and 7.4)

TEST(params_ref, examples_of_the_design) {
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> result<iterator> { return p.append_decoded("q", "a b&c"); }),
        at("http://h/?q=a%20b%26c", 0));
    EXPECT_EQ(edited("http://h/?a=1&b=2&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", "9"); }),
        at("http://h/?a=9&b=2", 0));
    EXPECT_EQ(edited("http://h/?a=1", [](params_ref& p) -> result<iterator> { return p.append("flag", std::nullopt); }),
        at("http://h/?a=1&flag", 1));
    EXPECT_EQ(edited("http://h/?a=1", [](params_ref& p) -> std::size_t { return p.erase("a"); }), at("http://h/", 1));
    EXPECT_EQ(edited("http://h/?x=1", [](params_ref& p) -> result<iterator> { return p.append("k", "v&w"); }),
        failed("http://h/?x=1", error::invalid_character));
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> result<iterator> { return p.append_decoded("q", "a b+c"); },
                  {.plus_as_space = true}),
        at("http://h/?q=a+b%2Bc", 0));
}

TEST(params_ref, examples_of_the_rewrite_by_key) {
    EXPECT_EQ(edited("?b=2&a=1&a=3", [](params_ref& p) -> std::size_t { return p.erase("a"); }), at("?b=2", 2));
    EXPECT_EQ(edited("?a&b&a", [](params_ref& p) -> std::size_t { return p.erase("a"); }), at("?b", 2));
    EXPECT_EQ(
        edited("?x;a&y", [](params_ref& p) -> std::size_t { return p.erase("a"); }, {.semicolon_separator = true}),
        at("?x;y", 1));
    EXPECT_EQ(
        edited("?b&a=1&a=2&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", "9"); }), at("?b&a=9", 1));
}

TEST(params_ref, a_single_empty_parameter_cannot_be_written) {
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), "", std::nullopt); }),
        at("?", 0));
    EXPECT_EQ(edited("", [](params_ref& p) -> result<iterator> { return p.append("", std::nullopt); }), at("?", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append("", std::nullopt); }), at("?", 0));
    EXPECT_EQ(edited("?&a", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }), at("", 0));
}

TEST(params_ref, append_and_insert) {
    EXPECT_EQ(edited("/p#f", [](params_ref& p) -> result<iterator> { return p.append("a", "1"); }), at("/p?a=1#f", 0));
    EXPECT_EQ(edited("?", [](params_ref& p) -> result<iterator> { return p.append("a", ""); }), at("?a=", 0));
    EXPECT_EQ(
        edited("?a;b", [](params_ref& p) -> result<iterator> { return p.append("c", std::nullopt); }), at("?a;b&c", 1));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(nth(p, 1), "b", std::nullopt); }),
        at("?a&b&c", 1));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(p.begin(), "x", "=y"); }),
        at("?x==y&a&c", 0));
    EXPECT_EQ(edited("?a&c", [](params_ref& p) -> result<iterator> { return p.insert(p.end(), "d", "4"); }),
        at("?a&c&d=4", 2));
    EXPECT_EQ(edited("?a", [](params_ref& p) -> result<iterator> { return p.insert_decoded(p.begin(), "k", "v w"); }),
        at("?k=v%20w&a", 0));
}

TEST(params_ref, original_forms_are_validated) {
    const auto append = [](std::string_view key, std::optional<std::string_view> value) -> auto {
        return [key, value](params_ref& p) -> result<iterator> { return p.append(key, value); };
    };
    EXPECT_EQ(edited("?x", append("a=b", std::nullopt)), failed("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("a&b", "c")), failed("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("a", "b#c")), failed("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("%zz", std::nullopt)), failed("?x", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?x", append("a", "%z")), failed("?x", error::invalid_percent_encoding));
    EXPECT_EQ(edited("?x", append("a", "b=c")), at("?x&a=b=c", 1));
    EXPECT_EQ(edited("?x", append("a;b", "c;d")), at("?x&a;b=c;d", 1));
    EXPECT_EQ(edited("?x", append("a;b", "c"), {.semicolon_separator = true}), failed("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", append("a", "c;d"), {.semicolon_separator = true}), failed("?x", error::invalid_character));
    EXPECT_EQ(edited("?x", [](params_ref& p) -> result<iterator> { return p.set("a", "b&c"); }),
        failed("?x", error::invalid_character));
}

TEST(params_ref, decoded_forms_are_encoded_by_the_rules) {
    const auto append = [](std::string_view key, std::string_view value) -> auto {
        return [key, value](params_ref& p) -> result<iterator> { return p.append_decoded(key, value); };
    };
    EXPECT_EQ(edited("?", append("a=b&c+d;e", "x y=%")), at("?a%3Db%26c%2Bd;e=x%20y%3D%25", 0));
    EXPECT_EQ(edited("?", append("a;b", "c d"), {.semicolon_separator = true}), at("?a%3Bb=c%20d", 0));
    EXPECT_EQ(edited("?", append("a b", "c+d"), {.plus_as_space = true}), at("?a+b=c%2Bd", 0));
    uri u = tight("?");
    ASSERT_TRUE(u.params({.plus_as_space = true}).append_decoded("a b", "c+d &=").has_value());
    EXPECT_EQ(u.params({.plus_as_space = true})[0].decoded_key(), "a b");
    EXPECT_EQ(u.params({.plus_as_space = true})[0].decoded_value(), "c+d &=");
}

TEST(params_ref, replace) {
    EXPECT_EQ(edited("?a=1&b", [](params_ref& p) -> result<iterator> { return p.replace(p.begin(), "x", "2"); }),
        at("?x=2&b", 0));
    EXPECT_EQ(edited("?a&b",
                  [](params_ref& p) -> result<iterator> { return p.replace_decoded(nth(p, 1), "y z", std::nullopt); }),
        at("?a&y%20z", 1));
    EXPECT_EQ(edited("?a;b#f", [](params_ref& p) -> result<iterator> { return p.replace(nth(p, 1), "c", ""); },
                  {.semicolon_separator = true}),
        at("?a;c=#f", 1));
}

TEST(params_ref, erase_at_a_position) {
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }), at("?a&c", 1));
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 2)); }), at("?a&b", 2));
    EXPECT_EQ(edited("?a&b&c", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), at("?b&c", 0));
    EXPECT_EQ(edited("/p?a#f", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), at("/p#f", 0));
    EXPECT_EQ(edited("?a&", [](params_ref& p) -> iterator { return p.erase(p.begin()); }), at("", 0));
    EXPECT_EQ(
        edited("?a;b&c", [](params_ref& p) -> iterator { return p.erase(nth(p, 1)); }, {.semicolon_separator = true}),
        at("?a;c", 1));
}

TEST(params_ref, erase_by_key_is_erase_at_each_match_from_the_last) {
    const std::vector<std::pair<std::string_view, std::string_view>> cases{{"?b&a&a", "a"}, {"?a&b&a&a", "a"},
        {"?a&a", "a"}, {"?a", "a"}, {"?&a", "a"}, {"?a&", "a"}, {"?a&&a&", ""}, {"?a&&a&", "a"}, {"?a=1&b=2&a=3", "a"},
        {"?b=2&a=1&a=3", "a"}, {"?a=1&b=2&a=3#f", "a"}, {"?x", "a"}, {"", "a"}, {"?", ""}, {"?a%62=1&ab=2&x", "ab"},
        {"?=1&=2&x", ""}, {"?a&b#f", "a"}, {"?a=1&a=2", "a=1"}};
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
                at(std::string{expected.text()}, count));
        }
    }
    for (const auto& [text, key] : std::vector<std::pair<std::string_view, std::string_view>>{
             {"?x;a&a;b", "a"}, {"?a;a&a;b;a", "a"}, {"?a;b", "a"}, {"?b;a", "a"}}) {
        const query_rules rules{.semicolon_separator = true};
        uri expected = tight(text);
        params_ref expected_params = expected.params(rules);
        const std::size_t count = erase_one_by_one(expected_params, key, rules);
        EXPECT_EQ(edited(
                      text, [key](params_ref& p) -> std::size_t { return p.erase(key); }, rules),
            at(std::string{expected.text()}, count))
            << text;
    }
    EXPECT_EQ(edited("?A=1&a=2&B", [](params_ref& p) -> std::size_t { return p.erase("a"); },
                  {.case_insensitive_keys = true}),
        at("?B", 2));
    EXPECT_EQ(edited("?a+b=1&a%20b=2&c", [](params_ref& p) -> std::size_t { return p.erase("a b"); },
                  {.plus_as_space = true}),
        at("?c", 2));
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
                        at(std::string{expected.text()}, index));
                }
            }
        }
    }
}

TEST(params_ref, set_without_a_match_appends_with_the_key_encoded) {
    EXPECT_EQ(
        edited("?b=1", [](params_ref& p) -> result<iterator> { return p.set("a b", "2"); }), at("?b=1&a%20b=2", 1));
    EXPECT_EQ(edited("", [](params_ref& p) -> result<iterator> { return p.set("a", std::nullopt); }), at("?a", 0));
    EXPECT_EQ(edited("?b=1", [](params_ref& p) -> result<iterator> { return p.set_decoded("a", "x&y"); }),
        at("?b=1&a=x%26y", 1));
    // The key text of the first match stays.
    EXPECT_EQ(edited("?%61=1&a=2", [](params_ref& p) -> result<iterator> { return p.set_decoded("a", "x y"); }),
        at("?%61=x%20y", 0));
}

TEST(params_ref, the_key_and_the_value_may_refer_to_the_value_itself) {
    EXPECT_EQ(
        edited("?a=1&b=2&a=3", [](params_ref& p) -> std::size_t { return p.erase(p.begin()->key()); }), at("?b=2", 2));
    EXPECT_EQ(
        edited("?a=1&b=2&a=3", [](params_ref& p) -> std::size_t { return p.erase(nth(p, 2)->key()); }), at("?b=2", 2));
    // The decoded key "x&y" of the first parameter is also the text of the next two with their separator, which
    // the erasing moves over.
    EXPECT_EQ(edited("?x%26y=1&x&y=2&b",
                  [](params_ref& p) -> std::size_t {
                      // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): the query is 15 bytes long
                      const std::string_view query{p.begin()->text().data(), 15};
                      return p.erase(query.substr(8, 3));
                  }),
        at("?x&y=2&b", 1));
    EXPECT_EQ(edited("?a=1&b=2&a=3", [](params_ref& p) -> result<iterator> { return p.set(p.begin()->key(), "9"); }),
        at("?a=9&b=2", 0));
    EXPECT_EQ(edited("?a=1&b=22&a=3", [](params_ref& p) -> result<iterator> { return p.set("a", nth(p, 1)->value()); }),
        at("?a=22&b=22", 0));
    EXPECT_EQ(edited("?a=1&b=2", [](params_ref& p) -> result<iterator> { return p.append("c", p.begin()->text()); }),
        at("?a=1&b=2&c=a=1", 2));
}

TEST(params_ref, clear_removes_the_query) {
    EXPECT_EQ(edited("http://h/?a&b#f", [](params_ref& p) -> void { p.clear(); }), plain("http://h/#f"));
    EXPECT_EQ(edited("http://h/?", [](params_ref& p) -> void { p.clear(); }), plain("http://h/"));
    EXPECT_EQ(edited("http://h/", [](params_ref& p) -> void { p.clear(); }), plain("http://h/"));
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
