#include "test_support.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/normalized_parts.hpp"
#include "uripp/normalize.hpp"
#include "uripp/parse.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::normalize_steps;
using uripp::result;
using uripp::scheme_normalization;
using uripp::syntax_normalization;
using uripp::uri;
using uripp::uri_view;
using uripp::detail::byte_rules;
using uripp::detail::normalization_plan;
using uripp::detail::plan_normalization;
using uripp::detail::rewrites;
using uripp::detail::scheme_entry;
using uripp_test::view_of;

/// The bytes that `rules` make of `text`, which are never more than those of `text`.
auto rewritten_bytes(std::string_view text, const byte_rules& rules) -> std::string {
    std::string out(text.size(), '\0');
    std::size_t length = 0;
    uripp::detail::for_each_normalized_byte(
        text, rules, [&out, &length](char c) noexcept -> void { out[length++] = c; });
    out.resize(length);
    return out;
}

TEST(detail_normalized_parts, byte_rules_rewrite_percent_encodings_and_letters) {
    EXPECT_EQ(rewritten_bytes("Ab%7e%2f%z", {}), "Ab%7e%2f%z");
    EXPECT_EQ(rewritten_bytes("Ab%7e%2f", {.decode_unreserved = true}), "Ab~%2f");
    EXPECT_EQ(rewritten_bytes("Ab%7e%2f", {.uppercase_hex = true}), "Ab%7E%2F");
    EXPECT_EQ(rewritten_bytes("Ab%2F%41", {.decode_unreserved = true, .lowercase = true}), "ab%2Fa");
    EXPECT_EQ(rewritten_bytes("Ab%2f", {.uppercase_hex = true, .lowercase = true}), "ab%2F");
    EXPECT_FALSE(rewrites("ab%2F", {.decode_unreserved = true, .uppercase_hex = true, .lowercase = true}));
    EXPECT_TRUE(rewrites("ab%2f", {.uppercase_hex = true}));
    EXPECT_TRUE(rewrites("a%2e", {.decode_unreserved = true}));
    EXPECT_FALSE(rewrites("", {.decode_unreserved = true, .uppercase_hex = true, .lowercase = true}));
}

static_assert(rewrites("A", {.lowercase = true}));
static_assert(!rewrites("a%2F", {.uppercase_hex = true, .lowercase = true}));

constexpr auto plan_of(std::string_view text, const normalize_steps& steps) -> normalization_plan {
    return plan_normalization(*uripp::parse(text), steps, std::nullopt);
}

static_assert(plan_of("http://example.com/a", scheme_normalization).changes_nothing());
static_assert(!plan_of("HTTP://example.com/a", syntax_normalization).changes_nothing());
static_assert(plan_of("http://[2001:DB8::1]/", syntax_normalization).host_canonicalized);
static_assert(plan_of("http://h:/", scheme_normalization).removes_port);

/// Whether normalization gives `u` back though its plan changes it: without an authority, a path that starts with
/// "/.//" loses "/." with its dot segments and gets it back from the legality rules.
auto gets_its_prefix_back(const uri_view& u) -> bool { return !u.has_authority() && u.path().starts_with("/.//"); }

TEST(detail_normalized_parts, the_plan_changes_nothing_exactly_when_the_text_stays) {
    const std::vector<std::string> texts = uripp_test::normalization_texts();
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const uri_view u = view_of(texts[i]);
        for (const normalize_steps& steps : uripp_test::steps_for(i)) {
            const std::optional<uripp::scheme_info> entry = scheme_entry(u, steps);
            const normalization_plan plan = plan_normalization(u, steps, entry);
            const result<uri> normal = uripp::normalize(u, steps);
            ASSERT_TRUE(normal.has_value()) << texts[i];
            const std::string_view text = normal->text();
            if (plan.changes_nothing()) {
                ASSERT_EQ(text, texts[i]) << ::testing::PrintToString(steps);
            } else if (text == texts[i]) {
                ASSERT_TRUE(gets_its_prefix_back(u)) << texts[i] << " " << ::testing::PrintToString(steps);
            }
            const std::optional<std::string> concatenated = uripp::detail::normalized_text(u, steps, entry);
            ASSERT_EQ(concatenated.has_value(), !plan.changes_nothing()) << texts[i];
            ASSERT_EQ(concatenated.value_or(texts[i]), text) << texts[i];

            // Idempotence, as the plan of the result sees it.
            const uri_view again = view_of(text);
            const normalization_plan next = plan_normalization(again, steps, scheme_entry(again, steps));
            ASSERT_TRUE(next.changes_nothing() || gets_its_prefix_back(again))
                << texts[i] << " " << ::testing::PrintToString(steps);
        }
    }
}

/// The storage and the concatenated text of the normalized parts of `text`.
auto stored_and_concatenated(std::string_view text, const normalize_steps& steps)
    -> std::pair<std::string, std::string> {
    const uri_view u = view_of(text);
    const normalization_plan plan = plan_normalization(u, steps, scheme_entry(u, steps));
    std::string storage;
    std::string concatenated = uripp::detail::concat(uripp::detail::normalized_parts(u, plan, storage)).text;
    return {storage, concatenated};
}

TEST(detail_normalized_parts, the_storage_holds_only_the_components_that_change) {
    using stored = std::pair<std::string, std::string>;
    EXPECT_EQ(stored_and_concatenated("HTTP://example.com/a/long/path?q#f", syntax_normalization),
        (stored{"http", "http://example.com/a/long/path?q#f"}));
    // The path loses its dot segments where it is written.
    EXPECT_EQ(stored_and_concatenated("http://h/a/./b/%7e/../c?%41", syntax_normalization),
        (stored{"/a/b/cA", "http://h/a/b/c?A"}));
    EXPECT_EQ(stored_and_concatenated("http://h/a/./b", syntax_normalization), (stored{"/a/b", "http://h/a/b"}));
    // The canonical host is in the plan, and the removed port and the "/" path in neither.
    EXPECT_EQ(stored_and_concatenated("http://[2001:DB8:0::1]:80", scheme_normalization),
        (stored{"", "http://[2001:db8::1]/"}));
}

} // namespace
