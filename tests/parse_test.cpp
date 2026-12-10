#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/parse.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

using uripp::error;
using uripp::grammar;
using uripp::reference_kind;
using uripp::uri_view;
using uripp_test::error_of;

using port_result = uripp::result<std::optional<std::uint16_t>>;

auto port_value(std::uint16_t value) -> port_result { return std::optional<std::uint16_t>{value}; }

/// The view of text that must parse; the empty view when it does not.
auto view_of(std::string_view text) -> uri_view {
    const uripp::result<uri_view> view = uripp::parse(text);
    EXPECT_TRUE(view.has_value()) << text << ": " << ::testing::PrintToString(error_of(view));
    return view ? *view : uri_view{};
}

TEST(parse, parse_gives_a_view_of_the_input_text) {
    constexpr std::string_view text = "HTTP://Example.COM:0080/%7e?Q#F";
    const uri_view view = view_of(text);
    EXPECT_EQ(view.text(), text); // case and percent-encodings unchanged
    EXPECT_EQ(view.text().data(), text.data());
    EXPECT_EQ(view.scheme(), "HTTP");
    EXPECT_EQ(view.path(), "/%7e");
}

TEST(parse, parse_follows_each_grammar) {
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

TEST(parse, parse_returns_the_errors_of_syntax_parsing_unchanged) {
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

/// Whether uripp::parse accepts an argument of type `S`.
template <class S>
concept parsable = requires(S&& text) { uripp::parse(std::forward<S>(text)); };

TEST(parse, parse_rejects_a_temporary_string_at_compile_time) {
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

// Options (PARSE-10, SEC-2)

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
    // The same result as parsing at run time.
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

} // namespace
