#include "test_support.hpp"
#include "uripp/error.hpp"
#include "uripp/resolve.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::result;
using uripp::uri;
using uripp::uri_view;
using uripp_test::allocations_since;
using uripp_test::consistent;
using uripp_test::error_of;
using uripp_test::tight;
using uripp_test::view_of;

static_assert(std::is_same_v<decltype(uripp::resolve(std::declval<uri_view>(), std::declval<uri>())), result<uri>>);

/// The text of `ref` resolved against `base`, both views; the error's name when it fails.
auto resolved(std::string_view base, std::string_view ref) -> std::string {
    const result<uri> r = uripp::resolve(view_of(base), view_of(ref));
    if (!r) {
        return ::testing::PrintToString(r.error());
    }
    EXPECT_TRUE(consistent(*r)) << base << " " << ref;
    return std::string{r->text()};
}

TEST(resolve, examples_of_each_case) {
    // A reference with a scheme is taken as it is, even with the scheme of the base.
    EXPECT_EQ(resolved("http://a/b/c/d;p?q", "http:g"), "http:g");
    EXPECT_EQ(resolved("http://a/b/c/d;p?q", "s:a/./b/../c?y#z"), "s:a/c?y#z");
    // An authority of the reference is taken whole: no userinfo of the base stays.
    EXPECT_EQ(resolved("http://user:pw@a:8/b", "//h/c"), "http://h/c");
    EXPECT_EQ(resolved("http://user:pw@a:8/b", "c"), "http://user:pw@a:8/c");
    EXPECT_EQ(resolved("file://", "//h"), "file://h");
    // A path that would read as an authority gets "/." before it.
    EXPECT_EQ(resolved("foo:/a/b", "..//c"), "foo:/.//c");
    EXPECT_EQ(resolved("foo:/a/b", "/..//c?q"), "foo:/.//c?q");
    // Nothing is normalized: "%2E%2E" is no dot segment, and the case stays.
    EXPECT_EQ(resolved("HTTP://A/b/c", "%2E%2E/g"), "HTTP://A/b/%2E%2E/g");
    // An empty path takes the path of the base as it is, and its query when the reference has none.
    EXPECT_EQ(resolved("http://a/b/../c?q#f", "?y"), "http://a/b/../c?y");
    EXPECT_EQ(resolved("http://a/b/../c?q#f", ""), "http://a/b/../c?q");
    EXPECT_EQ(resolved("http://a/b/../c?q#f", "#g"), "http://a/b/../c?q#g");
    EXPECT_EQ(resolved("foo:", "?y"), "foo:?y");
    // A relative path merges with the path of the base.
    EXPECT_EQ(resolved("mailto:x@y", "g"), "mailto:g");
    EXPECT_EQ(resolved("http://a", "g"), "http://a/g");
    EXPECT_EQ(resolved("foo:", "g:h/../x"), "g:/x");
    EXPECT_EQ(resolved("foo:a/b", "../../c"), "foo:/c");
    EXPECT_EQ(resolved("foo:a/b", "c"), "foo:a/c");
    EXPECT_EQ(resolved("foo:", "./a:b"), "foo:a:b");
    // The host type comes from the result.
    EXPECT_EQ(view_of(resolved("http://a/b", "//[::1]/c")).host_kind(), uripp::host_kind::ipv6);
}

TEST(resolve, a_base_without_a_scheme_is_no_uri) {
    for (const std::string_view base : {"", "a/b", "/a", "//h/a", "?q", "#f"}) {
        const allocations_since counter;
        EXPECT_EQ(error_of(uripp::resolve(view_of(base), view_of("g"))), error::base_not_uri) << base;
        EXPECT_EQ(counter.all(), 0U) << base;
    }
}

TEST(resolve, the_fragment_of_the_base_is_ignored) {
    EXPECT_EQ(resolved("http://a/b#f", "c"), "http://a/c");
    EXPECT_EQ(resolved("http://a/b#f", "?q"), "http://a/b?q");
    EXPECT_EQ(resolved("http://a/b#f", ""), "http://a/b");
}

TEST(resolve, values_and_views_resolve_alike) {
    const std::string_view base = "http://u@a/b/c?q#f";
    const std::string_view ref = "../d?y#z";
    const std::string expected = "http://u@a/d?y#z";
    const uri base_value = tight(base);
    const uri ref_value = tight(ref);
    EXPECT_EQ(uripp::resolve(view_of(base), view_of(ref))->text(), expected);
    EXPECT_EQ(uripp::resolve(view_of(base), ref_value)->text(), expected);
    EXPECT_EQ(uripp::resolve(base_value, view_of(ref))->text(), expected);
    EXPECT_EQ(uripp::resolve(base_value, ref_value)->text(), expected);
    EXPECT_EQ(uripp::resolve(tight(base), tight(ref))->text(), expected);
    // One object as both: a reference with a scheme resolves to itself without dot segments.
    EXPECT_EQ(uripp::resolve(base_value, base_value)->text(), base);
}

TEST(resolve, the_result_needs_neither_argument) {
    std::string base = "http://a/b/c/a-long-enough-segment?with=a&query";
    std::string ref = "d/another-long-enough-segment";
    const result<uri> r = uripp::resolve(view_of(base), view_of(ref));
    base.assign(base.size(), 'x');
    ref.assign(ref.size(), 'x');
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->text(), "http://a/b/c/d/another-long-enough-segment");
    EXPECT_TRUE(consistent(*r));
}

TEST(resolve, allocates_the_result_and_at_most_two_paths) {
    const std::string long_path = "/a/long/enough/path/to/need/the/heap/of/any/library";
    const std::string base_text = "http://a" + long_path + "?q";
    const uri_view base = view_of(base_text);
    const auto allocations = [&base](std::string_view ref_text, std::string_view expected) -> std::size_t {
        const uri_view ref = view_of(ref_text);
        const allocations_since counter;
        const result<uri> r = uripp::resolve(base, ref);
        const std::size_t count = counter.large();
        EXPECT_TRUE(r.has_value() && r->text() == expected) << ref_text;
        return count;
    };
    // The path of the base as it is.
    EXPECT_EQ(allocations("?y", "http://a" + long_path + "?y"), 1U);
    // The path of the reference as it is, without dot segments.
    EXPECT_EQ(allocations(long_path, "http://a" + long_path), 1U);
    // The dot segments removed from the path of the reference.
    EXPECT_EQ(allocations(long_path + "/./x", "http://a" + long_path + "/x"), 2U);
    // The merged path, without dot segments.
    const std::string merged = "http://a/a/long/enough/path/to/need/the/heap/of/any/x/y/z/and/more/segments/to/be/long";
    EXPECT_EQ(allocations("x/y/z/and/more/segments/to/be/long", merged), 2U);
    // The merged path, and then its dot segments removed.
    EXPECT_EQ(allocations("x/y/z/and/more/segments/to/be/long/enough/..", merged + "/"), 3U);
}

/// References over the tokens that matter to resolution: dot segments, empty and encoded ones, with or without a
/// scheme, an authority, a query and a fragment.
auto generated_references() -> std::vector<std::string> {
    const std::array<std::string_view, 5> segments{".", "..", "g", "", "%2E"};
    std::vector<std::string> paths;
    std::vector<std::string> relative{""};
    for (std::size_t length = 1; length <= 3; ++length) {
        std::vector<std::string> longer;
        for (const std::string& path : relative) {
            for (const std::string_view segment : segments) {
                longer.push_back(
                    path.empty() && length == 1 ? std::string{segment} : path + "/" + std::string{segment});
            }
        }
        for (const std::string& path : longer) {
            paths.push_back(path);
            paths.push_back("/" + path);
        }
        relative = std::move(longer);
    }
    paths.emplace_back("");
    std::vector<std::string> references;
    for (const std::string_view head : {"", "s:", "//h", "//", "s://u@h:1"}) {
        for (const std::string& path : paths) {
            for (const std::string_view tail : {"", "?y", "?", "#s", "?y#s"}) {
                references.push_back(std::string{head} + path + std::string{tail});
            }
        }
    }
    return references;
}

TEST(resolve, agrees_with_the_pseudocode_of_rfc_3986) {
    const std::array<std::string_view, 14> bases{"http://a/b/c/d;p?q", "http://a", "http://u:p@a:8/b/c?q#f",
        "http://a/", "foo:/a/b", "foo:a/b", "foo:", "mailto:x@y", "s://h/a/./b/../c", "s:/.//a", "file:///",
        "s://[::1]/x?y", "HTTP://A/%2E%2E/b", "foo:a"};
    std::size_t resolved_count = 0;
    std::size_t prefixed = 0;
    for (const std::string& ref_text : generated_references()) {
        if (!uripp::parse(ref_text)) {
            continue;
        }
        for (const std::string_view base : bases) {
            uri r;
            ASSERT_EQ(uripp_test::resolution_mismatch(base, ref_text, &r), std::nullopt);
            ++resolved_count;
            prefixed += (!r.has_authority() && r.path().starts_with("/.//")) ? 1 : 0;
        }
    }
    EXPECT_GT(resolved_count, 50'000U);
    EXPECT_GT(prefixed, 100U);
}

TEST(resolve, the_fuzz_input_splits_at_its_first_newline) {
    for (const std::string& ref : generated_references()) {
        EXPECT_EQ(uripp_test::resolve_input_mismatch(ref), std::nullopt);
    }
    EXPECT_EQ(uripp_test::resolve_input_mismatch("foo:a/b\n../..//c"), std::nullopt);
    EXPECT_EQ(uripp_test::resolve_input_mismatch("//h/a\nb"), std::nullopt);
}

} // namespace
