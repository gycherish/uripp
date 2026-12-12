#include "test_support.hpp"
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

} // namespace
