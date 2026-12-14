#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/error.hpp"
#include "uripp/normalize.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {

using uripp::normalize_steps;
using uripp::result;
using uripp::scheme_normalization;
using uripp::syntax_normalization;
using uripp::uri;
using uripp::uri_view;
using uripp_test::allocations_since;
using uripp_test::consistent;
using uripp_test::normalization_texts;
using uripp_test::spare;
using uripp_test::tight;
using uripp_test::view_of;

constexpr normalize_steps no_steps{};

/// The text of `text` normalized by `steps`, checked to be the same from a view, from a value, and in place.
auto normalized(std::string_view text, const normalize_steps& steps) -> std::string {
    const uri_view view = view_of(text);
    const result<uri> from_view = uripp::normalize(view, steps);
    const result<uri> from_value = uripp::normalize(uri{view}, steps);
    uri in_place{view};
    const result<void> changed = uripp::normalize_in_place(in_place, steps);
    EXPECT_TRUE(from_view.has_value() && from_value.has_value() && from_view->text() == from_value->text()) << text;
    EXPECT_TRUE(changed.has_value() && from_view.has_value() && in_place.text() == from_view->text()) << text;
    EXPECT_TRUE(from_view.has_value() && consistent(*from_view)) << text;
    EXPECT_TRUE(consistent(in_place)) << text;
    return from_view.has_value() ? std::string{from_view->text()} : std::string{};
}

TEST(normalize, examples) {
    struct example {
        std::string_view text;
        normalize_steps steps;
        std::string_view expected;
    };
    const std::array<example, 18> examples{{
        {.text = "eXAMPLE://a/./b/../b/%63/%7bfoo%7d",
            .steps = syntax_normalization,
            .expected = "example://a/b/c/%7Bfoo%7D"},
        {.text = "HTTP://www.EXAMPLE.com/", .steps = syntax_normalization, .expected = "http://www.example.com/"},
        {.text = "http://example.com", .steps = scheme_normalization, .expected = "http://example.com/"},
        {.text = "http://example.com:/", .steps = scheme_normalization, .expected = "http://example.com/"},
        {.text = "http://example.com:80/", .steps = scheme_normalization, .expected = "http://example.com/"},
        {.text = "HTTP://U%7e@Ex%41mple.COM:0080/a/%2E%2E/b?Q=%7e%2f#F",
            .steps = scheme_normalization,
            .expected = "http://U~@example.com/b?Q=~%2F#F"},
        {.text = "http://[2001:DB8:0:0::1]/", .steps = syntax_normalization, .expected = "http://[2001:db8::1]/"},
        {.text = "http://[::FFFF:C000:280]/",
            .steps = syntax_normalization,
            .expected = "http://[::ffff:192.0.2.128]/"},
        {.text = "http://%31.2.3.4/", .steps = syntax_normalization, .expected = "http://1.2.3.4/"},
        {.text = "/a/%2E%2E/b", .steps = syntax_normalization, .expected = "/b"},
        {.text = "foo:a/../b", .steps = syntax_normalization, .expected = "foo:a/../b"},
        {.text = "foo:/a/..//b", .steps = syntax_normalization, .expected = "foo:/.//b"},
        {.text = "http://h:08080/?#", .steps = scheme_normalization, .expected = "http://h:08080/?#"},
        {.text = "http://h:99999/", .steps = scheme_normalization, .expected = "http://h:99999/"},
        {.text = "//H:/p", .steps = scheme_normalization, .expected = "//h/p"},
        {.text = "mailto:A@B.COM", .steps = scheme_normalization, .expected = "mailto:A@B.COM"},
        {.text = "http://h/%2f", .steps = syntax_normalization, .expected = "http://h/%2F"},
        {.text = "foo://h", .steps = scheme_normalization, .expected = "foo://h"},
    }};
    for (const example& e : examples) {
        EXPECT_EQ(normalized(e.text, e.steps), e.expected) << e.text;
    }
}

TEST(normalize, each_step_alone) {
    constexpr std::string_view text = "HTTP://%7eU%2a@Ex%41mple.COM:80/a/./b/%2e%2E/c?%7eq%2a#%7Ef%2a";
    constexpr std::string_view ipv6 = "http://[2001:DB8::0:1]:";
    struct example {
        std::string_view text;
        normalize_steps steps;
        std::string_view expected;
    };
    const std::array<example, 14> examples{{
        {.text = text,
            .steps = {.lowercase_scheme = true},
            .expected = "http://%7eU%2a@Ex%41mple.COM:80/a/./b/%2e%2E/c?%7eq%2a#%7Ef%2a"},
        {.text = text,
            .steps = {.decode_unreserved = true},
            .expected = "HTTP://~U%2a@ExAmple.COM:80/a/./b/../c?~q%2a#~f%2a"},
        {.text = text,
            .steps = {.uppercase_percent_encoding = true},
            .expected = "HTTP://%7EU%2A@Ex%41mple.COM:80/a/./b/%2E%2E/c?%7Eq%2A#%7Ef%2A"},
        {.text = text,
            .steps = {.lowercase_host = true},
            .expected = "HTTP://%7eU%2a@ex%41mple.com:80/a/./b/%2e%2E/c?%7eq%2a#%7Ef%2a"},
        {.text = text, .steps = {.canonical_ipv6 = true}, .expected = text},
        {.text = text,
            .steps = {.remove_dot_segments = true},
            .expected = "HTTP://%7eU%2a@Ex%41mple.COM:80/a/b/%2e%2E/c?%7eq%2a#%7Ef%2a"},
        {.text = text, .steps = {.empty_path_as_slash = true}, .expected = text},
        {.text = text, .steps = {.remove_empty_port = true}, .expected = text},
        {.text = text,
            .steps = {.remove_default_port = true},
            .expected = "HTTP://%7eU%2a@Ex%41mple.COM/a/./b/%2e%2E/c?%7eq%2a#%7Ef%2a"},
        {.text = ipv6, .steps = {.lowercase_host = true}, .expected = "http://[2001:db8::0:1]:"},
        {.text = ipv6, .steps = {.canonical_ipv6 = true}, .expected = "http://[2001:db8::1]:"},
        {.text = ipv6, .steps = {.empty_path_as_slash = true}, .expected = "http://[2001:DB8::0:1]:/"},
        {.text = ipv6, .steps = {.remove_empty_port = true}, .expected = "http://[2001:DB8::0:1]"},
        {.text = "http://[v1.AbC]/", .steps = {.lowercase_host = true}, .expected = "http://[v1.abc]/"},
    }};
    for (const example& e : examples) {
        EXPECT_EQ(normalized(e.text, e.steps), e.expected) << e.text << " " << ::testing::PrintToString(e.steps);
    }
}

TEST(normalize, agrees_with_the_steps_of_rfc_3986_and_is_idempotent) {
    const std::vector<std::string> texts = normalization_texts();
    ASSERT_GT(texts.size(), 1500U);
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const uri_view view = view_of(texts[i]);
        for (const normalize_steps& steps : uripp_test::steps_for(i)) {
            const result<uri> once = uripp::normalize(view, steps);
            ASSERT_TRUE(once.has_value()) << texts[i];
            ASSERT_EQ(once->text(), uripp_test::normalize_by_rfc(texts[i], steps))
                << texts[i] << " " << ::testing::PrintToString(steps);
            ASSERT_TRUE(consistent(*once)) << texts[i];
            const result<uri> twice = uripp::normalize(*once, steps);
            ASSERT_TRUE(twice.has_value() && twice->text() == once->text())
                << texts[i] << " " << ::testing::PrintToString(steps);
            uri value = tight(texts[i]);
            ASSERT_TRUE(uripp::normalize_in_place(value, steps).has_value()) << texts[i];
            ASSERT_EQ(value.text(), once->text()) << texts[i];
            ASSERT_TRUE(consistent(value)) << texts[i];
        }
    }
}

TEST(normalize, with_a_scheme_table) {
    uripp::scheme_table table = uripp::scheme_table::builtin();
    table.set("foo", {.default_port = std::uint16_t{8080}, .empty_path_as_slash = true});
    ASSERT_TRUE(table.erase("http"));
    const auto with_table = [&table](std::string_view text) -> std::string {
        const result<uri> r = uripp::normalize(view_of(text), scheme_normalization, table);
        uri value = tight(text);
        EXPECT_TRUE(uripp::normalize_in_place(value, scheme_normalization, table).has_value()) << text;
        EXPECT_TRUE(r.has_value() && r->text() == value.text()) << text;
        return r.has_value() ? std::string{r->text()} : std::string{};
    };
    EXPECT_EQ(with_table("FOO://h:8080"), "foo://h/");
    EXPECT_EQ(with_table("foo://h:80"), "foo://h:80/");
    EXPECT_EQ(with_table("http://h:80"), "http://h:80");
    EXPECT_EQ(with_table("https://h:443"), "https://h/");
    EXPECT_EQ(normalized("foo://h:8080", scheme_normalization), "foo://h:8080");
}

TEST(normalize, an_already_normal_uri_is_copied_or_left_alone) {
    const std::string text = "http://example.com/a/long/enough/path?with=a&query#and-fragment";
    const uri_view view = view_of(text);
    for (const normalize_steps& steps : {no_steps, syntax_normalization, scheme_normalization}) {
        {
            const allocations_since counter;
            const result<uri> r = uripp::normalize(view, steps);
            EXPECT_EQ(counter.large(), 1U);
            EXPECT_TRUE(r.has_value() && r->text() == text && consistent(*r));
        }
        uri value = tight(text);
        const std::size_t capacity = value.capacity();
        {
            const allocations_since counter;
            const result<uri> r = uripp::normalize(value, steps);
            EXPECT_EQ(counter.large(), 1U);
            EXPECT_TRUE(r.has_value() && r->text() == text);
        }
        const allocations_since counter;
        EXPECT_TRUE(uripp::normalize_in_place(value, steps).has_value());
        EXPECT_EQ(counter.all(), 0U);
        EXPECT_EQ(value.capacity(), capacity);
        EXPECT_EQ(value.text(), text);
    }
}

TEST(normalize, in_place_reuses_the_capacity) {
    // Only the scheme changes: it is too short to need the heap.
    {
        uri value = spare("HTTP://example.com/a/long/enough/path?with=a&query#and-fragment");
        const std::size_t capacity = value.capacity();
        const allocations_since counter;
        EXPECT_TRUE(uripp::normalize_in_place(value, scheme_normalization).has_value());
        EXPECT_EQ(counter.large(), 0U);
        EXPECT_EQ(value.capacity(), capacity);
        EXPECT_EQ(value.text(), "http://example.com/a/long/enough/path?with=a&query#and-fragment");
        EXPECT_TRUE(consistent(value));
    }
    // The path is rewritten and loses its dot segments in the same buffer.
    {
        uri value = spare("http://example.com/a/long/./enough/path/with/%7e/../to/need/the/heap");
        const std::size_t capacity = value.capacity();
        const allocations_since counter;
        EXPECT_TRUE(uripp::normalize_in_place(value, scheme_normalization).has_value());
        EXPECT_EQ(counter.large(), 1U);
        EXPECT_EQ(value.capacity(), capacity);
        EXPECT_EQ(value.text(), "http://example.com/a/long/enough/path/with/to/need/the/heap");
        EXPECT_TRUE(consistent(value));
    }
    // Longer than the capacity: the new text is the one allocation.
    {
        const std::string host = "a-host-name-long-enough-to-need-the-heap.example";
        uri value = tight("http://" + host);
        const allocations_since counter;
        EXPECT_TRUE(uripp::normalize_in_place(value, scheme_normalization).has_value());
        EXPECT_LE(counter.large(), 1U);
        EXPECT_EQ(value.text(), "http://" + host + "/");
        EXPECT_TRUE(consistent(value));
    }
}

#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
TEST(normalize, in_place_whose_allocation_fails_throws_and_leaves_the_value_unchanged) {
    uri value = spare("http://example.com/a/long/./enough/path/with/%7e/../to/need/the/heap");
    const uri before = value;
    uripp_test::fail_next_large_allocation();
    EXPECT_THROW(
        { [[maybe_unused]] const result<void> r = uripp::normalize_in_place(value, scheme_normalization); },
        std::bad_alloc);
    EXPECT_EQ(value.text(), before.text());
    EXPECT_EQ(uripp::detail::access::offsets_of(value), uripp::detail::access::offsets_of(before));
}
#endif

TEST(normalize, without_steps_equivalence_is_character_level) {
    const std::vector<std::string> texts = normalization_texts();
    std::vector<uri_view> sample;
    for (std::size_t i = 0; i < texts.size(); i += 19) {
        sample.push_back(view_of(texts[i]));
    }
    sample.push_back(view_of("http://a"));
    sample.push_back(view_of("http://a"));
    const uripp::normalized_hash<no_steps> hash;
    for (const uri_view& a : sample) {
        EXPECT_EQ(hash(a), std::hash<uri_view>{}(a)) << a.text();
        EXPECT_EQ(hash(uri{a}), std::hash<uri_view>{}(a)) << a.text();
        for (const uri_view& b : sample) {
            ASSERT_EQ(uripp::normalized_equals(a, b, no_steps), a == b) << a.text() << " " << b.text();
            ASSERT_EQ(uripp::normalized_compare(a, uri{b}, no_steps), a <=> b) << a.text() << " " << b.text();
        }
    }
}

/// The components of a URI reference that a change can rewrite.
enum class part : std::uint8_t { scheme, userinfo, host, port, path, query, fragment };

/// The text of `u` with each component that it has replaced by change(part, original), and with `added_port` when it
/// has an authority but no port.
template <class Change>
auto rebuilt(const uri_view& u, const Change& change, const std::optional<std::string>& added_port = std::nullopt)
    -> std::string {
    std::string text;
    if (u.has_scheme()) {
        text += change(part::scheme, u.scheme()) + ":";
    }
    if (u.has_authority()) {
        text += "//";
        if (u.has_userinfo()) {
            text += change(part::userinfo, u.userinfo()) + "@";
        }
        text += change(part::host, u.host());
        if (u.has_port()) {
            text += ":" + change(part::port, u.port());
        } else if (added_port) {
            text += ":" + *added_port;
        }
    }
    text += change(part::path, u.path());
    if (u.has_query()) {
        text += "?" + change(part::query, u.query());
    }
    if (u.has_fragment()) {
        text += "#" + change(part::fragment, u.fragment());
    }
    return text;
}

auto unchanged(part /*p*/, std::string_view original) -> std::string { return std::string{original}; }

auto is_hex(char c) -> bool { return std::string_view{"0123456789ABCDEFabcdef"}.contains(c); }

auto flip_case(char c) -> char {
    if (c >= 'a' && c <= 'z') {
        return static_cast<char>(c - 'a' + 'A');
    }
    if (c >= 'A' && c <= 'Z') {
        return static_cast<char>(c - 'A' + 'a');
    }
    return c;
}

/// `text` with each of "a.~-" written as "%XX", and the digits of each other "%XX" flipped in case.
auto encoded_and_flipped(std::string_view text) -> std::string {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && is_hex(text[i + 1]) && is_hex(text[i + 2])) {
            out += '%';
            out += flip_case(text[i + 1]);
            out += flip_case(text[i + 2]);
            i += 2;
        } else if (std::string_view{"a.~-"}.contains(text[i])) {
            out += uripp_test::percent_encoded(text[i], text[i] == 'a');
        } else {
            out += text[i];
        }
    }
    return out;
}

/// Changes that keep a URI reference equivalent to itself under the syntax-based steps.
auto syntax_equivalents(const uri_view& u) -> std::vector<std::string> {
    std::vector<std::string> texts;
    // Unreserved bytes as "%XX", and the case of the hexadecimal digits.
    texts.push_back(rebuilt(u, [](part p, std::string_view original) -> std::string {
        return p == part::scheme || p == part::port ? std::string{original} : encoded_and_flipped(original);
    }));
    // Each "%XX" of an unreserved byte decoded, and the hexadecimal digits of the others in uppercase.
    texts.push_back(rebuilt(u, [](part p, std::string_view original) -> std::string {
        if (p == part::scheme || p == part::port) {
            return std::string{original};
        }
        return uripp_test::rfc_change_case(uripp_test::rfc_decode_unreserved(original), false);
    }));
    // The scheme and the host in uppercase.
    texts.push_back(rebuilt(u, [](part p, std::string_view original) -> std::string {
        std::string out{original};
        if (p == part::scheme || p == part::host) {
            for (char& c : out) {
                c = c >= 'a' && c <= 'z' ? flip_case(c) : c;
            }
        }
        return out;
    }));
    // A dot segment at the start of a path that starts with '/'.
    if (u.path().starts_with('/')) {
        texts.push_back(rebuilt(u, [](part p, std::string_view original) -> std::string {
            return p == part::path ? "/." + std::string{original} : std::string{original};
        }));
    }
    return texts;
}

/// Changes that keep a URI reference equivalent to itself under the scheme-based steps only.
auto scheme_equivalents(const uri_view& u) -> std::vector<std::string> {
    std::vector<std::string> texts;
    if (!u.has_authority()) {
        return texts;
    }
    const std::optional<uripp::scheme_info> entry =
        u.has_scheme() ? uripp::builtin_scheme(u.scheme()) : std::optional<uripp::scheme_info>{};
    if (!u.has_port()) {
        texts.push_back(rebuilt(u, unchanged, ""));
        if (entry && entry->default_port) {
            texts.push_back(rebuilt(u, unchanged, std::to_string(*entry->default_port)));
            texts.push_back(rebuilt(u, unchanged, "00" + std::to_string(*entry->default_port)));
        }
    }
    if (entry && entry->empty_path_as_slash && u.path() == "/") {
        texts.push_back(rebuilt(u, [](part p, std::string_view original) -> std::string {
            return p == part::path ? std::string{} : std::string{original};
        }));
    }
    return texts;
}

/// Whether `a` and `b` are equivalent under `Steps` by the comparison, the order and the hash. The function objects
/// only call them, and the order test checks that they agree.
template <normalize_steps Steps> auto equivalent(const uri_view& a, const uri_view& b) -> bool {
    return uripp::normalized_equals(a, b, Steps) &&
        uripp::normalized_compare(uri{b}, a, Steps) == std::weak_ordering::equivalent &&
        uripp::normalized_hash<Steps>{}(a) == uripp::normalized_hash<Steps>{}(b);
}

TEST(normalize, changes_that_keep_equivalence_keep_it) {
    const std::vector<std::string> texts = normalization_texts();
    std::size_t checked = 0;
    for (const std::string& text : texts) {
        const uri_view u = view_of(text);
        for (const std::string& other : syntax_equivalents(u)) {
            if (const result<uri_view> v = uripp::parse(other)) {
                ASSERT_TRUE(equivalent<syntax_normalization>(u, *v)) << text << " " << other;
                ASSERT_TRUE(equivalent<scheme_normalization>(u, *v)) << text << " " << other;
                ++checked;
            }
        }
        for (const std::string& other : scheme_equivalents(u)) {
            if (const result<uri_view> v = uripp::parse(other)) {
                ASSERT_TRUE(equivalent<scheme_normalization>(u, *v)) << text << " " << other;
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, texts.size() * 3);
}

TEST(normalize, the_order_is_that_of_the_normalized_texts) {
    const std::vector<std::string> texts = normalization_texts();
    std::vector<uri_view> sample;
    for (std::size_t i = 0; i < texts.size(); i += 31) {
        sample.push_back(view_of(texts[i]));
    }
    for (const normalize_steps& steps : {syntax_normalization, scheme_normalization}) {
        std::vector<std::string> normal;
        normal.reserve(sample.size());
        for (const uri_view& u : sample) {
            normal.push_back(normalized(u.text(), steps));
        }
        for (std::size_t i = 0; i < sample.size(); ++i) {
            for (std::size_t j = 0; j < sample.size(); ++j) {
                const std::weak_ordering order = uripp::normalized_compare(sample[i], sample[j], steps);
                ASSERT_EQ(order, normal[i] <=> normal[j]) << sample[i].text() << " " << sample[j].text();
                ASSERT_EQ(uripp::normalized_equals(sample[i], sample[j], steps), order == 0)
                    << sample[i].text() << " " << sample[j].text();
            }
        }
    }
    const uripp::normalized_less<scheme_normalization> less;
    const uripp::normalized_equal_to<scheme_normalization> equal_to;
    for (const uri_view& a : sample) {
        for (const uri_view& b : sample) {
            ASSERT_EQ(less(a, b), uripp::normalized_compare(a, b, scheme_normalization) < 0)
                << a.text() << " " << b.text();
            ASSERT_EQ(equal_to(a, b), uripp::normalized_equals(a, b, scheme_normalization))
                << a.text() << " " << b.text();
        }
    }
}

TEST(normalize, function_objects_serve_containers_and_find_views) {
    using hash = uripp::normalized_hash<scheme_normalization>;
    using equal_to = uripp::normalized_equal_to<scheme_normalization>;
    using less = uripp::normalized_less<scheme_normalization>;
    std::unordered_set<uri, hash, equal_to> hashed;
    std::set<uri, less> ordered;
    for (const std::string_view text : {"http://example.com", "HTTP://EXAMPLE.COM:80/", "http://example.com:/",
             "http://example.com/./", "http://other.example/"}) {
        hashed.insert(tight(text));
        ordered.insert(tight(text));
    }
    EXPECT_EQ(hashed.size(), 2U);
    EXPECT_EQ(ordered.size(), 2U);
    EXPECT_TRUE(hashed.contains(view_of("http://Example.com:0080")));
    EXPECT_TRUE(ordered.contains(view_of("http://Example.com:0080")));
    EXPECT_FALSE(hashed.contains(view_of("https://example.com/")));
    EXPECT_FALSE(ordered.contains(view_of("https://example.com/")));

    uripp::scheme_table table = uripp::scheme_table::builtin();
    table.set("foo", {.default_port = std::uint16_t{8080}, .empty_path_as_slash = true});
    std::unordered_set<uri, hash, equal_to> hashed_by_table(8, hash{table}, equal_to{table});
    hashed_by_table.insert(tight("foo://h:8080"));
    hashed_by_table.insert(tight("FOO://H/"));
    EXPECT_EQ(hashed_by_table.size(), 1U);
    EXPECT_TRUE(hashed_by_table.contains(view_of("foo://h")));
    std::set<uri, less> ordered_by_table(less{table});
    ordered_by_table.insert(tight("foo://h:8080"));
    ordered_by_table.insert(tight("FOO://H/"));
    EXPECT_EQ(ordered_by_table.size(), 1U);
    // The built-in table has no entry for foo.
    EXPECT_FALSE(equal_to{}(view_of("foo://h"), view_of("foo://h:8080")));
}

TEST(normalize, comparing_normal_uris_allocates_nothing) {
    const uri a = tight("http://example.com/a/long/enough/path?with=a&query#and-fragment");
    const uri_view b = view_of("http://example.com/a/long/enough/path?with=a&query#and-other-fragment");
    const allocations_since counter;
    const uripp::normalized_hash<scheme_normalization> hash;
    const uripp::normalized_equal_to<scheme_normalization> equal_to;
    const uripp::normalized_less<scheme_normalization> less;
    EXPECT_FALSE(uripp::normalized_equals(a, b, scheme_normalization));
    EXPECT_EQ(uripp::normalized_compare(a, b, scheme_normalization), std::weak_ordering::less);
    EXPECT_NE(hash(a), hash(b));
    EXPECT_FALSE(equal_to(a, b));
    EXPECT_TRUE(less(a, b));
    EXPECT_EQ(counter.all(), 0U);
}

} // namespace
