#include "test_support.hpp"
#include "uripp/normalize.hpp"
#include "uripp/resolve.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <string_view>
#include <utility>

namespace {

using uripp::result;
using uripp::uri;
using uripp_test::consistent;
using uripp_test::tight;
using uripp_test::view_of;

/// A reference and its resolution.
using resolution_example = std::pair<std::string_view, std::string_view>;

// RFC 3986 section 5.4, against the base "http://a/b/c/d;p?q": 23 normal examples, then 19 abnormal ones.
constexpr std::array<resolution_example, 42> rfc_3986_examples{{
    {"g:h", "g:h"},
    {"g", "http://a/b/c/g"},
    {"./g", "http://a/b/c/g"},
    {"g/", "http://a/b/c/g/"},
    {"/g", "http://a/g"},
    {"//g", "http://g"},
    {"?y", "http://a/b/c/d;p?y"},
    {"g?y", "http://a/b/c/g?y"},
    {"#s", "http://a/b/c/d;p?q#s"},
    {"g#s", "http://a/b/c/g#s"},
    {"g?y#s", "http://a/b/c/g?y#s"},
    {";x", "http://a/b/c/;x"},
    {"g;x", "http://a/b/c/g;x"},
    {"g;x?y#s", "http://a/b/c/g;x?y#s"},
    {"", "http://a/b/c/d;p?q"},
    {".", "http://a/b/c/"},
    {"./", "http://a/b/c/"},
    {"..", "http://a/b/"},
    {"../", "http://a/b/"},
    {"../g", "http://a/b/g"},
    {"../..", "http://a/"},
    {"../../", "http://a/"},
    {"../../g", "http://a/g"},

    {"../../../g", "http://a/g"},
    {"../../../../g", "http://a/g"},
    {"/./g", "http://a/g"},
    {"/../g", "http://a/g"},
    {"g.", "http://a/b/c/g."},
    {".g", "http://a/b/c/.g"},
    {"g..", "http://a/b/c/g.."},
    {"..g", "http://a/b/c/..g"},
    {"./../g", "http://a/b/g"},
    {"./g/.", "http://a/b/c/g/"},
    {"g/./h", "http://a/b/c/g/h"},
    {"g/../h", "http://a/b/c/h"},
    {"g;x=1/./y", "http://a/b/c/g;x=1/y"},
    {"g;x=1/../y", "http://a/b/c/y"},
    {"g?y/./x", "http://a/b/c/g?y/./x"},
    {"g?y/../x", "http://a/b/c/g?y/../x"},
    {"g#s/./x", "http://a/b/c/g#s/./x"},
    {"g#s/../x", "http://a/b/c/g#s/../x"},
    {"http:g", "http:g"},
}};

constexpr std::string_view rfc_3986_base = "http://a/b/c/d;p?q";

TEST(conformance, rfc_3986_resolution_examples_on_views) {
    for (const auto& [reference, target] : rfc_3986_examples) {
        const result<uri> r = uripp::resolve(view_of(rfc_3986_base), view_of(reference));
        ASSERT_TRUE(r.has_value()) << reference;
        EXPECT_EQ(r->text(), target) << reference;
        EXPECT_TRUE(consistent(*r)) << reference;
    }
}

TEST(conformance, rfc_3986_resolution_examples_on_values) {
    const uri base = tight(rfc_3986_base);
    for (const auto& [reference, target] : rfc_3986_examples) {
        const result<uri> r = uripp::resolve(base, tight(reference));
        ASSERT_TRUE(r.has_value()) << reference;
        EXPECT_EQ(r->text(), target) << reference;
    }
}

/// Two URI references and whether they are equivalent under the syntax-based steps and under the scheme-based ones.
struct equivalence_example {
    std::string_view a;
    std::string_view b;
    bool syntax_based;
    bool scheme_based;
};

// RFC 3986 sections 6.2.2 and 6.2.3, and the differences those sections keep.
constexpr std::array<equivalence_example, 12> rfc_3986_equivalence_examples{{
    {.a = "example://a/b/c/%7Bfoo%7D",
        .b = "eXAMPLE://a/./b/../b/%63/%7bfoo%7d",
        .syntax_based = true,
        .scheme_based = true},
    {.a = "HTTP://www.EXAMPLE.com/", .b = "http://www.example.com/", .syntax_based = true, .scheme_based = true},
    {.a = "http://a/%3a", .b = "http://a/%3A", .syntax_based = true, .scheme_based = true},
    {.a = "http://a/%7Esmith", .b = "http://a/~smith", .syntax_based = true, .scheme_based = true},
    {.a = "http://a/a/b/c/./../../g", .b = "http://a/a/g", .syntax_based = true, .scheme_based = true},
    {.a = "http://example.com", .b = "http://example.com/", .syntax_based = false, .scheme_based = true},
    {.a = "http://example.com/", .b = "http://example.com:/", .syntax_based = false, .scheme_based = true},
    {.a = "http://example.com:/", .b = "http://example.com:80/", .syntax_based = false, .scheme_based = true},
    // The case of a path and the "%XX" of a reserved byte are significant; so is a trailing "/".
    {.a = "http://a/A", .b = "http://a/a", .syntax_based = false, .scheme_based = false},
    {.a = "http://a/%2F", .b = "http://a//", .syntax_based = false, .scheme_based = false},
    {.a = "http://example.com/data", .b = "http://example.com/data/", .syntax_based = false, .scheme_based = false},
    // 443 is the default port of https, not of http.
    {.a = "http://example.com:443/", .b = "http://example.com/", .syntax_based = false, .scheme_based = false},
}};

TEST(conformance, rfc_3986_equivalence_examples) {
    for (const auto& [a, b, syntax_based, scheme_based] : rfc_3986_equivalence_examples) {
        EXPECT_EQ(uripp::normalized_equals(view_of(a), view_of(b), uripp::syntax_normalization), syntax_based)
            << a << " " << b;
        EXPECT_EQ(uripp::normalized_equals(tight(a), tight(b), uripp::scheme_normalization), scheme_based)
            << a << " " << b;
    }
}

TEST(conformance, rfc_3986_normalization_examples) {
    const result<uri> syntax_based =
        uripp::normalize(view_of("eXAMPLE://a/./b/../b/%63/%7bfoo%7d"), uripp::syntax_normalization);
    ASSERT_TRUE(syntax_based.has_value());
    EXPECT_EQ(syntax_based->text(), "example://a/b/c/%7Bfoo%7D");
    for (const std::string_view text :
        {"http://example.com", "http://example.com/", "http://example.com:/", "http://example.com:80/"}) {
        const result<uri> scheme_based = uripp::normalize(view_of(text), uripp::scheme_normalization);
        ASSERT_TRUE(scheme_based.has_value()) << text;
        EXPECT_EQ(scheme_based->text(), "http://example.com/") << text;
    }
}

} // namespace
