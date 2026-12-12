#include "test_support.hpp"
#include "uripp/authority_view.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::grammar;
using uripp::reference_kind;
using uripp::uri_view;
using uripp_test::error_of;
using uripp_test::port_value;
using uripp_test::view_of;

TEST(parse, gives_a_view_of_the_input_text) {
    constexpr std::string_view text = "HTTP://Example.COM:0080/%7e?Q#F";
    const uri_view view = view_of(text);
    EXPECT_EQ(view.text(), text); // case and percent-encodings unchanged
    EXPECT_EQ(view.text().data(), text.data());
    EXPECT_EQ(view.scheme(), "HTTP");
    EXPECT_EQ(view.path(), "/%7e");
}

TEST(parse, follows_each_grammar) {
    EXPECT_TRUE(uripp::parse("a:b").has_value());
    EXPECT_TRUE(uripp::parse("//h/p").has_value());
    EXPECT_TRUE(uripp::parse("http://a/b#c", grammar::uri).has_value());
    EXPECT_EQ(error_of(uripp::parse("//h/p", grammar::uri)), error::missing_scheme);
    EXPECT_EQ(error_of(uripp::parse("", grammar::uri)), error::missing_scheme);
    EXPECT_TRUE(uripp::parse("a:b", grammar::absolute_uri).has_value());
    EXPECT_EQ(error_of(uripp::parse("http://a/b#c", grammar::absolute_uri)), error::fragment_not_allowed);
    EXPECT_TRUE(uripp::parse("//h/p", grammar::relative_ref).has_value());
    EXPECT_EQ(error_of(uripp::parse("a:b", grammar::relative_ref)), error::scheme_not_allowed);
}

TEST(parse, returns_the_errors_of_the_parser_unchanged) {
    const std::array<std::string_view, 12> inputs{"1a:b", "a%2", "http://a b/", "http://a@b@c/", "http://u:p%zz@h/",
        "//h:x y@z", "http://h:8%30/", "http://[::1", "http://[::1/x]", "http://[::1]x/", "http://a/[x]",
        "foo://h#a#b"};
    for (const std::string_view text : inputs) {
        SCOPED_TRACE(text);
        const uripp::result<uri_view> view = uripp::parse(text);
        ASSERT_FALSE(view.has_value());
        EXPECT_EQ(error_of(view), error_of(uripp::detail::parse_offsets(text)));
    }
    EXPECT_EQ(error_of(uripp::parse("http://a b/")), error::invalid_character);
    EXPECT_EQ(error_of(uripp::parse("1a:b")), error::colon_in_first_segment);
    EXPECT_EQ(error_of(uripp::parse("abcd", grammar::uri_reference, {.max_input_length = 3})), error::input_too_long);
    EXPECT_TRUE(uripp::parse("abc", grammar::uri_reference, {.max_input_length = 3}).has_value());
}

template <class S>
concept parsable = requires(S&& text) { uripp::parse(std::forward<S>(text)); };

TEST(parse, rejects_a_temporary_string_at_compile_time) {
    static_assert(!parsable<std::string>);
    static_assert(!parsable<const std::string>);
    static_assert(parsable<std::string&>);
    static_assert(parsable<const std::string&>);
    static_assert(parsable<std::string_view>);
    static_assert(parsable<decltype("abc")>);
    static_assert(parsable<const char*>);
    const std::string text = "http://h/";
    EXPECT_TRUE(uripp::parse(text).has_value());
}

TEST(parse, default_limit_is_8000000_bytes) {
    const std::string at_limit(8'000'000, 'a');
    EXPECT_TRUE(uripp::parse(at_limit).has_value());
    const std::string over_limit(8'000'001, 'a');
    EXPECT_EQ(error_of(uripp::parse(over_limit)), error::input_too_long);
}

TEST(parse, limit_above_max_length_counts_as_max_length) {
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    EXPECT_TRUE(uripp::parse("a", grammar::uri_reference, {.max_input_length = largest}).has_value());
    EXPECT_EQ(uripp::parse("a", grammar::uri_reference, {.max_input_length = largest}), uripp::parse("a"));
}

TEST(parse, literal_parses_with_the_uri_reference_grammar) {
    using namespace uripp::literals;
    constexpr uri_view absolute = "http://example.com:8080/a?b#c"_uri;
    EXPECT_EQ(absolute.host(), "example.com");
    EXPECT_EQ(absolute.port_number(), port_value(8080));
    const uri_view relative = "/api/v1"_uri;
    EXPECT_EQ(relative.reference_kind(), reference_kind::absolute_path);
    EXPECT_EQ(""_uri, uri_view{});
    const std::string text = "foo://u@[v1.x]:/p?q#f";
    EXPECT_EQ(uripp::detail::access::offsets_of("foo://u@[v1.x]:/p?q#f"_uri),
        uripp::detail::access::offsets_of(view_of(text)));
    EXPECT_EQ("foo://u@[v1.x]:/p?q#f"_uri, view_of(text));
}

TEST(parse, literal_is_found_with_using_namespace_uripp_literals) {
    using namespace uripp::literals;
    constexpr uri_view view = "http://h/p"_uri;
    EXPECT_EQ(view.host(), "h");
    EXPECT_EQ(view.path(), "/p");
}

TEST(parse, literal_is_found_with_using_namespace_uripp) {
    using namespace uripp;
    constexpr uri_view view = "mailto:a@b"_uri;
    EXPECT_EQ(view.scheme(), "mailto");
    EXPECT_EQ(view.reference_kind(), reference_kind::uri);
}

// The entries for parts of a URI

using uripp::authority_view;
using uripp::host_kind;
using uripp::origin_form_view;
using uripp::param_view;
using uripp::params_view;
using uripp::query_rules;
using uripp::segments_view;

struct failing_case {
    std::string_view text;
    error expected;
};

/// The query when there is one, or nothing.
auto query_or_none(const origin_form_view& view) -> std::optional<std::string_view> {
    return view.has_query() ? std::optional{view.query()} : std::nullopt;
}

auto elements_of(const segments_view& segments) -> std::vector<std::string_view> {
    return {segments.begin(), segments.end()};
}

TEST(parse, origin_form_reads_a_path_and_a_query) {
    struct row {
        std::string_view text;
        std::string_view path;
        std::optional<std::string_view> query;
    };
    const std::array<row, 6> rows{{
        {.text = "/", .path = "/", .query = std::nullopt},
        {.text = "/a/b?q=1", .path = "/a/b", .query = "q=1"},
        {.text = "/a?", .path = "/a", .query = ""},
        {.text = "/a?b?c", .path = "/a", .query = "b?c"},
        {.text = "//evil.com/x", .path = "//evil.com/x", .query = std::nullopt},
        {.text = "/a:b/@?/?", .path = "/a:b/@", .query = "/?"},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const uripp::result<origin_form_view> view = uripp::parse_origin_form(r.text);
        ASSERT_TRUE(view.has_value()) << ::testing::PrintToString(error_of(view));
        EXPECT_EQ(view->text().data(), r.text.data());
        EXPECT_EQ(view->path(), r.path);
        EXPECT_EQ(query_or_none(*view), r.query);
    }
    const uripp::result<origin_form_view> evil = uripp::parse_origin_form("//evil.com/x");
    ASSERT_TRUE(evil.has_value());
    EXPECT_EQ(elements_of(evil->segments()), (std::vector<std::string_view>{"", "evil.com", "x"}));
}

TEST(parse, origin_form_fails_on_text_that_is_no_origin_form) {
    const std::array<failing_case, 13> cases{{
        {.text = "", .expected = error::missing_leading_slash},
        {.text = "a/b", .expected = error::missing_leading_slash},
        {.text = "*", .expected = error::missing_leading_slash},
        {.text = "http://h/", .expected = error::missing_leading_slash},
        {.text = "/a#f", .expected = error::fragment_not_allowed},
        {.text = "/a?b#f", .expected = error::fragment_not_allowed},
        {.text = "/a#%zz", .expected = error::fragment_not_allowed},
        {.text = "/a b", .expected = error::invalid_character},
        {.text = "//[::1]/", .expected = error::invalid_character},
        {.text = "/a?b c", .expected = error::invalid_character},
        {.text = "/a b#f", .expected = error::invalid_character},
        {.text = "/a%zz", .expected = error::invalid_percent_encoding},
        {.text = "/a?%2", .expected = error::invalid_percent_encoding},
    }};
    for (const failing_case& c : cases) {
        EXPECT_EQ(error_of(uripp::parse_origin_form(c.text)), c.expected) << c.text;
        EXPECT_EQ(error_of(uripp::parse_origin_form(c.text)), error_of(uripp::detail::parse_origin_form_table(c.text)))
            << c.text;
    }
}

TEST(parse, authority_reads_its_components) {
    struct row {
        std::string_view text;
        std::optional<std::string_view> userinfo;
        std::string_view host;
        host_kind kind;
        std::optional<std::string_view> port;
    };
    const std::array<row, 8> rows{{
        {.text = "example.com:443",
            .userinfo = std::nullopt,
            .host = "example.com",
            .kind = host_kind::name,
            .port = "443"},
        {.text = "127.0.0.1:8080",
            .userinfo = std::nullopt,
            .host = "127.0.0.1",
            .kind = host_kind::ipv4,
            .port = "8080"},
        {.text = "[::1]:443", .userinfo = std::nullopt, .host = "[::1]", .kind = host_kind::ipv6, .port = "443"},
        {.text = "localhost",
            .userinfo = std::nullopt,
            .host = "localhost",
            .kind = host_kind::name,
            .port = std::nullopt},
        {.text = "h:", .userinfo = std::nullopt, .host = "h", .kind = host_kind::name, .port = ""},
        {.text = "u@h:1", .userinfo = "u", .host = "h", .kind = host_kind::name, .port = "1"},
        {.text = "a,b", .userinfo = std::nullopt, .host = "a,b", .kind = host_kind::name, .port = std::nullopt},
        {.text = "", .userinfo = std::nullopt, .host = "", .kind = host_kind::name, .port = std::nullopt},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const uripp::result<authority_view> view = uripp::parse_authority(r.text);
        ASSERT_TRUE(view.has_value()) << ::testing::PrintToString(error_of(view));
        EXPECT_EQ(view->text().data(), r.text.data());
        EXPECT_EQ(view->has_userinfo() ? std::optional{view->userinfo()} : std::nullopt, r.userinfo);
        EXPECT_EQ(view->host(), r.host);
        EXPECT_EQ(view->host_kind(), r.kind);
        EXPECT_EQ(view->has_port() ? std::optional{view->port()} : std::nullopt, r.port);
    }
}

TEST(parse, authority_fails_on_text_that_is_no_authority) {
    const std::array<failing_case, 16> cases{{
        {.text = "h/x", .expected = error::invalid_character},
        {.text = "h?x", .expected = error::invalid_character},
        {.text = "h#x", .expected = error::invalid_character},
        {.text = "a b", .expected = error::invalid_character},
        {.text = "a@b@c", .expected = error::invalid_character},
        {.text = "[::1]/x", .expected = error::invalid_character},
        {.text = "h:x y@z", .expected = error::invalid_character},
        {.text = "//h", .expected = error::invalid_character},
        {.text = "[::1", .expected = error::invalid_ip_literal},
        {.text = "[::1/x]", .expected = error::invalid_ip_literal},
        {.text = "[1.2.3.4]", .expected = error::invalid_ip_literal},
        {.text = "h:8x", .expected = error::invalid_port},
        {.text = "h:80:90", .expected = error::invalid_port},
        {.text = "h:80/x", .expected = error::invalid_port},
        {.text = "h%zz", .expected = error::invalid_percent_encoding},
        {.text = "u%2@h", .expected = error::invalid_percent_encoding},
    }};
    for (const failing_case& c : cases) {
        EXPECT_EQ(error_of(uripp::parse_authority(c.text)), c.expected) << c.text;
        EXPECT_EQ(error_of(uripp::parse_authority(c.text)), error_of(uripp::detail::parse_authority_table(c.text)))
            << c.text;
    }
}

TEST(parse, path_splits_into_segments) {
    const uripp::result<segments_view> relative = uripp::parse_path("a:b/c");
    ASSERT_TRUE(relative.has_value());
    EXPECT_FALSE(relative->is_absolute());
    EXPECT_EQ(elements_of(*relative), (std::vector<std::string_view>{"a:b", "c"}));
    const uripp::result<segments_view> double_slash = uripp::parse_path("//a");
    ASSERT_TRUE(double_slash.has_value());
    EXPECT_TRUE(double_slash->is_absolute());
    EXPECT_EQ(elements_of(*double_slash), (std::vector<std::string_view>{"", "a"}));
    const uripp::result<segments_view> empty = uripp::parse_path("");
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->empty());
    constexpr std::string_view text = "/a%2Fb/c";
    const uripp::result<segments_view> encoded = uripp::parse_path(text);
    ASSERT_TRUE(encoded.has_value());
    EXPECT_EQ(encoded->front(), "a%2Fb");
    EXPECT_EQ(encoded->front().data(), text.data() + 1);
}

TEST(parse, path_fails_on_text_that_is_no_path) {
    const std::array<failing_case, 5> cases{{
        {.text = "a?b", .expected = error::invalid_character},
        {.text = "a#b", .expected = error::invalid_character},
        {.text = "a b", .expected = error::invalid_character},
        {.text = "[x]", .expected = error::invalid_character},
        {.text = "a%zz", .expected = error::invalid_percent_encoding},
    }};
    for (const failing_case& c : cases) {
        EXPECT_EQ(error_of(uripp::parse_path(c.text)), c.expected) << c.text;
        EXPECT_EQ(error_of(uripp::parse_path(c.text)), error_of(uripp::detail::check_path(c.text))) << c.text;
    }
}

TEST(parse, query_splits_into_parameters_by_the_rules) {
    const uripp::result<params_view> two = uripp::parse_query("a=1&b");
    ASSERT_TRUE(two.has_value());
    EXPECT_EQ(two->size(), 2U);
    EXPECT_EQ((*two)[0].value(), "1");
    EXPECT_FALSE((*two)[1].has_value());
    const uripp::result<params_view> question = uripp::parse_query("b?c");
    ASSERT_TRUE(question.has_value());
    EXPECT_EQ(question->size(), 1U);
    const uripp::result<params_view> empty = uripp::parse_query("");
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->empty());
    const uripp::result<params_view> form = uripp::parse_query("name=J+Doe&x=%26", {.plus_as_space = true});
    ASSERT_TRUE(form.has_value());
    EXPECT_EQ(form->get_or("name"), "J Doe");
    EXPECT_EQ(form->get_or("x"), "&");
    const uripp::result<params_view> semicolons = uripp::parse_query("a=1;A=2", {.semicolon_separator = true});
    ASSERT_TRUE(semicolons.has_value());
    EXPECT_EQ(semicolons->size(), 2U);
    EXPECT_EQ(semicolons->count("a"), 1U);
    const uripp::result<params_view> folded =
        uripp::parse_query("a=1;A=2", {.semicolon_separator = true, .case_insensitive_keys = true});
    ASSERT_TRUE(folded.has_value());
    EXPECT_EQ(folded->count("a"), 2U);
}

TEST(parse, query_fails_on_text_that_is_no_query) {
    const std::array<failing_case, 4> cases{{
        {.text = "a#b", .expected = error::invalid_character},
        {.text = "a[b", .expected = error::invalid_character},
        {.text = "a b", .expected = error::invalid_character},
        {.text = "a=%4", .expected = error::invalid_percent_encoding},
    }};
    for (const failing_case& c : cases) {
        for (const query_rules rules :
            {query_rules{}, query_rules{.semicolon_separator = true, .plus_as_space = true}}) {
            EXPECT_EQ(error_of(uripp::parse_query(c.text, rules)), c.expected) << c.text;
        }
        EXPECT_EQ(error_of(uripp::parse_query(c.text)), error_of(uripp::detail::check_query(c.text))) << c.text;
    }
}

TEST(parse, part_entries_follow_the_limit_of_the_options) {
    constexpr uripp::parse_options three{.max_input_length = 3};
    EXPECT_TRUE(uripp::parse_origin_form("/ab", three).has_value());
    EXPECT_EQ(error_of(uripp::parse_origin_form("/abc", three)), error::input_too_long);
    EXPECT_EQ(error_of(uripp::parse_origin_form("a b#", three)), error::input_too_long);
    EXPECT_TRUE(uripp::parse_authority("h:1", three).has_value());
    EXPECT_EQ(error_of(uripp::parse_authority("h:10", three)), error::input_too_long);
    EXPECT_TRUE(uripp::parse_path("a/b", three).has_value());
    EXPECT_EQ(error_of(uripp::parse_path("a/bc", three)), error::input_too_long);
    EXPECT_TRUE(uripp::parse_query("a=b", {}, three).has_value());
    EXPECT_EQ(error_of(uripp::parse_query("a=bc", {}, three)), error::input_too_long);

    constexpr uripp::parse_options largest{.max_input_length = std::numeric_limits<std::size_t>::max()};
    EXPECT_TRUE(uripp::parse_origin_form("/", largest).has_value());
    EXPECT_TRUE(uripp::parse_authority("h", largest).has_value());
    EXPECT_TRUE(uripp::parse_path("p", largest).has_value());
    EXPECT_TRUE(uripp::parse_query("q", {}, largest).has_value());
}

TEST(parse, part_entries_default_limit_is_8000000_bytes) {
    std::string at_limit(8'000'000, 'a');
    EXPECT_TRUE(uripp::parse_authority(at_limit).has_value());
    EXPECT_TRUE(uripp::parse_path(at_limit).has_value());
    EXPECT_TRUE(uripp::parse_query(at_limit).has_value());
    at_limit[0] = '/';
    EXPECT_TRUE(uripp::parse_origin_form(at_limit).has_value());
    // Too long whatever the content: the missing '/' is not looked at.
    const std::string over_limit(8'000'001, 'a');
    EXPECT_EQ(error_of(uripp::parse_origin_form(over_limit)), error::input_too_long);
    EXPECT_EQ(error_of(uripp::parse_authority(over_limit)), error::input_too_long);
    EXPECT_EQ(error_of(uripp::parse_path(over_limit)), error::input_too_long);
    EXPECT_EQ(error_of(uripp::parse_query(over_limit)), error::input_too_long);
}

template <class S>
concept origin_form_parsable = requires(S&& text) { uripp::parse_origin_form(std::forward<S>(text)); };

template <class S>
concept authority_parsable = requires(S&& text) { uripp::parse_authority(std::forward<S>(text)); };

template <class S>
concept path_parsable = requires(S&& text) { uripp::parse_path(std::forward<S>(text), uripp::parse_options{}); };

template <class S>
concept query_parsable =
    requires(S&& text) { uripp::parse_query(std::forward<S>(text), query_rules{}, uripp::parse_options{}); };

TEST(parse, part_entries_reject_a_temporary_string_at_compile_time) {
    static_assert(!origin_form_parsable<std::string> && !origin_form_parsable<const std::string>);
    static_assert(!authority_parsable<std::string> && !authority_parsable<const std::string>);
    static_assert(!path_parsable<std::string> && !path_parsable<const std::string>);
    static_assert(!query_parsable<std::string> && !query_parsable<const std::string>);
    static_assert(origin_form_parsable<std::string&> && origin_form_parsable<const std::string&>);
    static_assert(authority_parsable<std::string&> && authority_parsable<const std::string&>);
    static_assert(path_parsable<std::string&> && path_parsable<const std::string&>);
    static_assert(query_parsable<std::string&> && query_parsable<const std::string&>);
    static_assert(origin_form_parsable<std::string_view> && origin_form_parsable<decltype("/")>);
    static_assert(authority_parsable<std::string_view> && authority_parsable<const char*>);
    static_assert(path_parsable<std::string_view> && path_parsable<decltype("a")>);
    static_assert(query_parsable<std::string_view> && query_parsable<const char*>);
    const std::string text = "/a?b";
    EXPECT_TRUE(uripp::parse_origin_form(text).has_value());
    EXPECT_TRUE(uripp::parse_query(text).has_value());
}

TEST(parse, part_entries_and_their_views_allocate_nothing) {
    const uripp_test::allocations_since counter;
    const uripp::result<origin_form_view> origin_form = uripp::parse_origin_form("/a/b?q=1&r");
    const uripp::result<authority_view> authority = uripp::parse_authority("u@[::1]:443");
    const uripp::result<segments_view> path = uripp::parse_path("a/b%2F");
    const uripp::result<params_view> query = uripp::parse_query("a=1&b+c=2", {.plus_as_space = true});
    const bool parsed = origin_form.has_value() && authority.has_value() && path.has_value() && query.has_value();
    const bool read = parsed && origin_form->segments().back() == "b" && origin_form->params().contains("r") &&
        origin_form->target().size() == 10 && authority->host_ipv6().has_value() &&
        authority->port_number().has_value() && authority->host_and_port() == "[::1]:443" && path->back() == "b%2F" &&
        query->count("b c") == 1 && query->find_last("a") == query->begin();
    const std::size_t allocations = counter.all();
    EXPECT_TRUE(parsed);
    EXPECT_TRUE(read);
    EXPECT_EQ(allocations, 0U);
}

TEST(parse, path_and_query_entries_agree_with_the_origin_form) {
    struct row {
        std::string_view text;
        std::optional<error> expected;
    };
    const std::array<row, 14> paths{{
        {.text = "", .expected = std::nullopt},
        {.text = "a:b/c", .expected = std::nullopt},
        {.text = "/a", .expected = std::nullopt},
        {.text = "//a", .expected = std::nullopt},
        {.text = "a@b", .expected = std::nullopt},
        {.text = "a b", .expected = error::invalid_character},
        {.text = "[::1]", .expected = error::invalid_character},
        {.text = "a\x80", .expected = error::invalid_character},
        {.text = "a%zz", .expected = error::invalid_percent_encoding},
        {.text = "a%2", .expected = error::invalid_percent_encoding},
        {.text = "%", .expected = error::invalid_percent_encoding},
        {.text = "a b%zz", .expected = error::invalid_character},
        {.text = "%zz b", .expected = error::invalid_percent_encoding},
        {.text = "a/b:c/", .expected = std::nullopt},
    }};
    for (const row& r : paths) {
        EXPECT_EQ(error_of(uripp::parse_path(r.text)), r.expected) << r.text;
        const std::string target = "/" + std::string{r.text};
        EXPECT_EQ(error_of(uripp::parse_origin_form(target)), r.expected) << r.text;
    }
    const std::array<row, 9> queries{{
        {.text = "", .expected = std::nullopt},
        {.text = "a=1&b", .expected = std::nullopt},
        {.text = "b?c", .expected = std::nullopt},
        {.text = "a/b", .expected = std::nullopt},
        {.text = "a=1;b=2", .expected = std::nullopt},
        {.text = "a[b", .expected = error::invalid_character},
        {.text = "a b", .expected = error::invalid_character},
        {.text = "a%zz", .expected = error::invalid_percent_encoding},
        {.text = "%4", .expected = error::invalid_percent_encoding},
    }};
    for (const row& r : queries) {
        EXPECT_EQ(error_of(uripp::parse_query(r.text)), r.expected) << r.text;
        const std::string target = "/?" + std::string{r.text};
        EXPECT_EQ(error_of(uripp::parse_origin_form(target)), r.expected) << r.text;
    }
}

// Invariants over generated texts. The entries share their scanning with parse, so each check compares two ways to
// read the same bytes: a wrong character set, start or stop in one entry makes them differ.

using uripp_test::path_and_query_texts;

/// Texts over the bytes that matter to an authority, without '/', '?' and '#'.
auto authority_texts() -> std::vector<std::string> {
    std::vector<std::string> texts = uripp_test::all_texts("a1:@[]v.%", 5);
    const std::vector<std::string> tokens{"a", "1", ":", "@", "[", "]", "::1", "v1.x", "127.0.0.1", "%41", "%", "%zz",
        " ", "80", "u:p@", "[::ffff:1.2.3.4]", ",", "~", "[v7.", "1.2.3.04"};
    for (std::string& text : uripp_test::random_texts(tokens, 6, 3000)) {
        texts.push_back(std::move(text));
    }
    return texts;
}

auto offset_in(std::string_view whole, std::string_view part) -> std::size_t {
    return static_cast<std::size_t>(part.data() - whole.data());
}

/// The checks on the segments of `path`, which must be their text: backward is forward reversed, and the segments
/// joined with '/' after the leading one of an absolute path give the path back.
auto check_segments(const segments_view& segments, std::string_view path) -> void {
    const std::vector<std::string_view> forward = elements_of(segments);
    const std::vector<std::string_view> backward = uripp_test::walked_backward(segments);
    ASSERT_EQ(backward.size(), forward.size());
    for (std::size_t i = 0; i < forward.size(); ++i) {
        EXPECT_EQ(backward[forward.size() - 1 - i].data(), forward[i].data());
        EXPECT_EQ(backward[forward.size() - 1 - i].size(), forward[i].size());
    }
    EXPECT_EQ(segments.size(), forward.size());
    EXPECT_EQ(segments.is_absolute(), path.starts_with('/'));
    const std::size_t rest = segments.is_absolute() ? 1 : 0;
    if (rest == path.size()) {
        EXPECT_TRUE(forward.empty());
        return;
    }
    ASSERT_EQ(forward.size(), static_cast<std::size_t>(std::ranges::count(path.substr(rest), '/')) + 1);
    std::size_t next = rest;
    for (const std::string_view segment : forward) {
        EXPECT_EQ(offset_in(path, segment), next);
        EXPECT_FALSE(segment.contains('/'));
        next = offset_in(path, segment) + segment.size() + 1;
    }
    EXPECT_EQ(next, path.size() + 1);
    EXPECT_EQ(segments.front().data(), forward.front().data());
    EXPECT_EQ(segments.front().size(), forward.front().size());
    EXPECT_EQ(segments.back().data(), forward.back().data());
    EXPECT_EQ(segments.back().size(), forward.back().size());
}

auto lowercase(std::string text) -> std::string {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

/// The checks on the parameters of `query`, which must be their text, split by `rules`: backward is forward reversed;
/// the parameters joined with the separators give the query back; and find, find_last and count agree with a forward
/// walk that compares decoded keys.
auto check_params(const params_view& params, std::string_view query, const query_rules& rules) -> void {
    const std::vector<param_view> forward{params.begin(), params.end()};
    const std::vector<param_view> backward = uripp_test::walked_backward(params);
    ASSERT_EQ(backward.size(), forward.size());
    for (std::size_t i = 0; i < forward.size(); ++i) {
        const param_view& b = backward[forward.size() - 1 - i];
        EXPECT_EQ(b.text().data(), forward[i].text().data());
        EXPECT_EQ(b.text().size(), forward[i].text().size());
        EXPECT_EQ(b.key().size(), forward[i].key().size());
        EXPECT_EQ(b.value().data(), forward[i].value().data());
        EXPECT_EQ(b.value().size(), forward[i].value().size());
        EXPECT_EQ(b.has_value(), forward[i].has_value());
    }
    if (query.empty()) {
        EXPECT_TRUE(forward.empty());
        return;
    }
    const auto is_separator = [&rules](char c) -> bool { return c == '&' || (rules.semicolon_separator && c == ';'); };
    ASSERT_EQ(forward.size(), static_cast<std::size_t>(std::ranges::count_if(query, is_separator)) + 1);
    std::size_t next = 0;
    for (const param_view& param : forward) {
        const std::string_view text = param.text();
        EXPECT_EQ(offset_in(query, text), next);
        EXPECT_FALSE(std::ranges::any_of(text, is_separator));
        EXPECT_EQ(param.key().data(), text.data());
        EXPECT_FALSE(param.key().contains('='));
        if (param.has_value()) {
            EXPECT_EQ(text.substr(param.key().size(), 1), "=");
            EXPECT_EQ(offset_in(text, param.value()), param.key().size() + 1);
            EXPECT_EQ(param.value().size(), text.size() - param.key().size() - 1);
        } else {
            EXPECT_EQ(param.key().size(), text.size());
        }
        next = offset_in(query, text) + text.size() + 1;
    }
    EXPECT_EQ(next, query.size() + 1);

    const auto folded = [&rules](std::string key) -> std::string {
        return rules.case_insensitive_keys ? lowercase(std::move(key)) : key;
    };
    for (const std::string& key : {forward.front().decoded_key(), forward.back().decoded_key()}) {
        std::size_t first = forward.size();
        std::size_t last = forward.size();
        std::size_t count = 0;
        for (std::size_t i = 0; i < forward.size(); ++i) {
            if (folded(forward[i].decoded_key()) == folded(key)) {
                first = count == 0 ? i : first;
                last = i;
                ++count;
            }
        }
        EXPECT_EQ(uripp_test::index_of(params, params.find(key)), first);
        EXPECT_EQ(uripp_test::index_of(params, params.find_last(key)), last);
        EXPECT_EQ(params.count(key), count);
    }
}

/// The rules that the bits of `n` select, so that the texts run through all eight.
auto rules_for(std::size_t n) -> query_rules {
    return query_rules{
        .semicolon_separator = (n & 1U) != 0, .plus_as_space = (n & 2U) != 0, .case_insensitive_keys = (n & 4U) != 0};
}

TEST(parse, origin_form_reads_the_path_and_the_query_that_parse_does) {
    for (const std::string& s : path_and_query_texts()) {
        for (const std::string& text : {s, "/" + s}) {
            const uripp::result<origin_form_view> part = uripp::parse_origin_form(text);
            // A path that starts with "//" is read as an authority by parse.
            if (!part || part->path().starts_with("//")) {
                continue;
            }
            const uripp::result<uri_view> whole = uripp::parse(text);
            ASSERT_TRUE(whole.has_value()) << text;
            EXPECT_EQ(whole->path(), part->path()) << text;
            EXPECT_EQ(whole->has_query(), part->has_query()) << text;
            EXPECT_EQ(whole->query(), part->query()) << text;
            EXPECT_EQ(whole->target(), part->target()) << text;
            EXPECT_EQ(whole->resource(), part->resource()) << text;
        }
    }
}

TEST(parse, authority_reads_the_components_that_parse_does_after_two_slashes) {
    for (const std::string& text : authority_texts()) {
        const uripp::result<authority_view> part = uripp::parse_authority(text);
        const std::string with_slashes = "//" + text;
        const uripp::result<uri_view> whole = uripp::parse(with_slashes);
        ASSERT_EQ(error_of(part), error_of(whole)) << text;
        if (!part || !whole) {
            continue;
        }
        EXPECT_EQ(whole->authority(), part->text()) << text;
        EXPECT_EQ(whole->has_userinfo(), part->has_userinfo()) << text;
        EXPECT_EQ(whole->userinfo(), part->userinfo()) << text;
        EXPECT_EQ(whole->has_user(), part->has_user()) << text;
        EXPECT_EQ(whole->user(), part->user()) << text;
        EXPECT_EQ(whole->has_password(), part->has_password()) << text;
        EXPECT_EQ(whole->password(), part->password()) << text;
        EXPECT_EQ(whole->host(), part->host()) << text;
        EXPECT_EQ(whole->host_kind(), part->host_kind()) << text;
        EXPECT_EQ(whole->host_address(), part->host_address()) << text;
        EXPECT_EQ(whole->host_ipv4(), part->host_ipv4()) << text;
        EXPECT_EQ(whole->host_ipv6(), part->host_ipv6()) << text;
        EXPECT_EQ(whole->has_port(), part->has_port()) << text;
        EXPECT_EQ(whole->port(), part->port()) << text;
        EXPECT_EQ(whole->port_number(), part->port_number()) << text;
        EXPECT_EQ(whole->host_and_port(), part->host_and_port()) << text;
    }
}

TEST(parse, path_entry_agrees_with_the_origin_form_after_a_slash) {
    for (const std::string& s : path_and_query_texts()) {
        const std::string_view t = std::string_view{s}.substr(0, s.find_first_of("?#"));
        SCOPED_TRACE(t);
        const uripp::result<segments_view> path = uripp::parse_path(t);
        const std::string slash_t = "/" + std::string{t};
        const uripp::result<origin_form_view> origin_form = uripp::parse_origin_form(slash_t);
        EXPECT_EQ(error_of(path), error_of(origin_form));
        if (path) {
            check_segments(*path, t);
        }
        if (origin_form) {
            check_segments(origin_form->segments(), origin_form->path());
        }
    }
}

TEST(parse, query_entry_agrees_with_the_origin_form_after_a_slash_and_a_question_mark) {
    const std::vector<std::string> texts = path_and_query_texts();
    for (std::size_t n = 0; n < texts.size(); ++n) {
        const std::string_view u = std::string_view{texts[n]}.substr(0, texts[n].find('#'));
        const query_rules rules = rules_for(n);
        SCOPED_TRACE(u);
        const uripp::result<params_view> query = uripp::parse_query(u, rules);
        const std::string slash_u = "/?" + std::string{u};
        const uripp::result<origin_form_view> origin_form = uripp::parse_origin_form(slash_u);
        EXPECT_EQ(error_of(query), error_of(origin_form));
        if (query) {
            check_params(*query, u, rules);
        }
        if (origin_form) {
            check_params(origin_form->params(rules), origin_form->query(), rules);
        }
    }
}

} // namespace
