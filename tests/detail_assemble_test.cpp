#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::error;
using uripp::detail::component;
using uripp::detail::piece;
using uripp::detail::pieces;
using uripp::detail::uri_parts;
using uripp_test::all_components;
using uripp_test::error_of;

auto same_head(const uripp::detail::path_head& a, const uripp::detail::path_head& b) -> bool {
    return a.empty == b.empty && a.starts_with_slash == b.starts_with_slash &&
        a.starts_with_double_slash == b.starts_with_double_slash &&
        a.colon_in_first_segment == b.colon_in_first_segment;
}

/// Where a parse puts each component.
auto extents_of_parse(std::string_view text) -> uripp::detail::component_extents {
    const auto table = uripp::detail::parse_offsets(text);
    EXPECT_TRUE(table.has_value()) << text;
    uripp::detail::component_extents extents{};
    for (const component c : all_components) {
        if (table && table->has(c, text.size())) {
            extents[uripp::detail::extent_index(c)] = table->range(c, text.size());
        }
    }
    return extents;
}

// Pieces (design section 8.1)

TEST(detail_assemble, saturating_add) {
    using uripp::detail::saturating_add;
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(saturating_add(1, 2), 3U);
    EXPECT_EQ(saturating_add(largest - 1, 1), largest);
    EXPECT_EQ(saturating_add(largest - 1, 2), largest);
    EXPECT_EQ(saturating_add(largest, largest), largest);
}

TEST(detail_assemble, a_piece_writes_its_text_or_its_encoding) {
    const piece text{"a b"};
    EXPECT_EQ(text.length(), 3U);
    EXPECT_FALSE(text.is_encoded());
    std::string out(3, '?');
    EXPECT_EQ(text.write(out.data()), out.data() + 3);
    EXPECT_EQ(out, "a b");

    const piece encoded = piece::encoded("a b+%", uripp::query_chars, true);
    EXPECT_EQ(encoded.length(), 9U);
    EXPECT_TRUE(encoded.is_encoded());
    out.assign(9, '?');
    EXPECT_EQ(encoded.write(out.data()), out.data() + 9);
    EXPECT_EQ(out, uripp::encode("a b+%", uripp::query_chars, {.space_as_plus = true}));
    EXPECT_EQ(out, "a+b%2B%25");

    EXPECT_EQ(piece{}.length(), 0U);
    EXPECT_EQ((pieces{piece{"ab"}, piece::encoded(" ", uripp::path_chars, false), piece{}}.length()), 5U);
    EXPECT_EQ((pieces{piece{"ab"}, piece{"c"}}.count()), 2U);
}

TEST(detail_assemble, the_head_of_pieces_is_that_of_the_path_they_write) {
    // Every path of up to 4 bytes from the alphabet, split into two text pieces at every place, and encoded.
    const std::string alphabet = "/:a %";
    std::vector<std::string> paths{""};
    for (std::size_t i = 0; i < paths.size() && paths[i].size() < 4; ++i) {
        for (const char c : alphabet) {
            paths.push_back(paths[i] + c);
        }
    }
    for (const std::string& path : paths) {
        const std::string_view p{path};
        for (std::size_t split = 0; split <= p.size(); ++split) {
            const pieces two{piece{p.substr(0, split)}, piece{p.substr(split)}};
            EXPECT_TRUE(same_head(two.head(), uripp::detail::path_head_of(p))) << path << " " << split;
        }
        for (const bool plus : {false, true}) {
            const piece encoded = piece::encoded(p, uripp::path_chars, plus);
            const std::string written = uripp::encode(p, uripp::path_chars, {.space_as_plus = plus});
            EXPECT_TRUE(same_head(pieces{piece{""}, encoded}.head(), uripp::detail::path_head_of(written))) << path;
        }
    }
}

// Assembly (design sections 8.2 to 8.4)

TEST(detail_assemble, assembles_every_combination_of_components) {
    const std::vector<std::string_view> paths{"", "/", "a", "a:b", "//x", "/a/b", "./a:b", "a/b:c", "%3A:"};
    std::size_t count = 0;
    for (int mask = 0; mask < 64; ++mask) {
        for (const std::string_view path : paths) {
            uri_parts parts{.has_authority = (mask & 2) != 0, .path = {piece{path}}};
            std::string expected;
            if ((mask & 1) != 0) {
                parts.scheme = piece{"s"};
                expected += "s:";
            }
            if (parts.has_authority) {
                expected += "//";
                if ((mask & 4) != 0) {
                    parts.user = piece{"u"};
                    parts.password = piece{"p"};
                    expected += "u:p@";
                }
                parts.host = piece{"h"};
                expected += "h";
                if ((mask & 8) != 0) {
                    parts.port = piece{"8"};
                    expected += ":8";
                }
            }
            expected += uripp::detail::legality_prefix((mask & 1) != 0, parts.has_authority, path);
            expected += path;
            if ((mask & 16) != 0) {
                parts.query = pieces{piece{"q"}};
                expected += "?q";
            }
            if ((mask & 32) != 0) {
                parts.fragment = piece{"f"};
                expected += "#f";
            }
            SCOPED_TRACE(expected);
            const auto assembled = uripp::detail::assemble(parts);
            ASSERT_TRUE(assembled.has_value());
            EXPECT_EQ(assembled->text, expected);
            EXPECT_EQ(assembled->offsets, uripp::detail::parse_offsets(expected));
            const auto concatenated = uripp::detail::concat(parts);
            EXPECT_EQ(concatenated.text, expected);
            EXPECT_EQ(concatenated.components, extents_of_parse(expected));
            ++count;
        }
    }
    EXPECT_EQ(count, 576U);
}

TEST(detail_assemble, empty_components_exist) {
    const uri_parts parts{.scheme = piece{""},
        .has_authority = true,
        .user = piece{""},
        .password = piece{""},
        .host = piece{""},
        .port = piece{""},
        .path = {},
        .query = pieces{},
        .fragment = piece{""}};
    const auto concatenated = uripp::detail::concat(parts);
    EXPECT_EQ(concatenated.text, "://:@:?#");
    EXPECT_EQ(concatenated.components[uripp::detail::extent_index(component::user)],
        (uripp::detail::text_range{.begin = 3, .end = 3}));
}

TEST(detail_assemble, a_uri_from_parts_takes_their_text) {
    const uri_parts parts{.scheme = piece{"http"},
        .has_authority = true,
        .host = piece::encoded("\xC3\xA9t\xC3\xA9", uripp::host_name_chars, false),
        .path = {piece{"a"}, piece{"/"}, piece::encoded("b c", uripp::path_chars, false)},
        .query = pieces{piece{"x=1"}, piece{"&"}, piece{"y"}}};
    const auto assembled = uripp::detail::assemble(parts);
    ASSERT_TRUE(assembled.has_value());
    EXPECT_EQ(assembled->text, "http://%C3%A9t%C3%A9/a/b%20c?x=1&y");
    const auto value = uripp::detail::access::construct<uripp::uri>(assembled->text, assembled->offsets);
    EXPECT_TRUE(uripp_test::consistent(value));
    EXPECT_EQ(value.host_kind(), uripp::host_kind::name);
}

TEST(detail_assemble, grown_capacity_grows_by_half_within_the_limits) {
    using uripp::detail::grown_capacity;
    std::string text;
    text.reserve(100);
    const std::size_t c = text.capacity();
    EXPECT_EQ(grown_capacity(text, c), c);
    EXPECT_EQ(grown_capacity(text, 1), c);
    EXPECT_EQ(grown_capacity(text, c + 1), c + (c / 2));
    EXPECT_EQ(grown_capacity(text, 10 * c), 10 * c);
    EXPECT_EQ(grown_capacity(text, uripp::max_length), uripp::max_length);
}

TEST(detail_assemble, rewrite_works_in_place_when_it_can) {
    std::string text = "s://h/path?query#fragment";
    text.reserve(100);
    const char* const buffer = text.data();
    const std::size_t capacity = text.capacity();
    const std::string_view old{text};
    // The kept parts in order, the new ones elsewhere: in place, whether the kept parts move left or right.
    uri_parts parts{.scheme = piece{old.substr(0, 1)},
        .has_authority = true,
        .host = piece{"longer-host"},
        .path = {piece{old.substr(5, 5)}},
        .query = pieces{piece{"q"}},
        .fragment = piece{old.substr(17)}};
    auto offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "s://longer-host/path?q#fragment");
    EXPECT_EQ(text.data(), buffer);
    EXPECT_EQ(text.capacity(), capacity);
    EXPECT_EQ(offsets, uripp::detail::parse_offsets(text));

    // Kept parts out of order: a new buffer, with the same capacity.
    const std::string_view now{text};
    parts = uri_parts{.path = {piece{now.substr(16, 4)}, piece{now.substr(4, 1)}}};
    offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "pathl");
    EXPECT_EQ(text.capacity(), capacity);
}

TEST(detail_assemble, rewrite_grows_into_a_new_buffer) {
    std::string text = "s:a";
    text.shrink_to_fit();
    const std::size_t capacity = text.capacity();
    const std::string path(capacity + 1, 'p');
    const uri_parts parts{.scheme = piece{"s"}, .path = {piece{path}}};
    const auto offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "s:" + path);
    EXPECT_GE(text.capacity(), capacity + (capacity / 2));
}

TEST(detail_assemble, a_result_longer_than_max_length_fails_before_writing) {
    // Sixteen views of one block add up past max_length, so the test allocates only a sixteenth of it.
    const std::string block((uripp::max_length / 16) + 1, '/');
    const piece p{block};
    const pieces eight{p, p, p, p, p, p, p, p};
    const uri_parts parts{.path = eight, .query = eight};
    EXPECT_EQ(error_of(uripp::detail::assemble(parts)), error::result_too_long);
    std::string text = "s:a";
    EXPECT_EQ(error_of(uripp::detail::rewrite(text, parts)), error::result_too_long);
    EXPECT_EQ(text, "s:a");
}

// Rewriting by key (design section 8.5)

TEST(detail_assemble, rewrite_params_without_a_query_or_a_match_changes_nothing) {
    for (const std::string_view input : {"http://h/", "http://h/?", "http://h/?b=1&c#f"}) {
        std::string text{input};
        const auto offsets = uripp::detail::parse_offsets(text);
        ASSERT_TRUE(offsets.has_value());
        const pieces value{piece{"=1"}};
        for (const pieces* v : {static_cast<const pieces*>(nullptr), &value}) {
            const auto rewritten = uripp::detail::rewrite_params(text, *offsets, {}, "a", v);
            ASSERT_TRUE(rewritten.has_value());
            EXPECT_EQ(rewritten->erased, 0U);
            EXPECT_EQ(rewritten->offsets, *offsets);
            EXPECT_EQ(text, input);
        }
    }
}

TEST(detail_assemble, rewrite_params_counts_what_it_removes) {
    std::string text = "?a=1&b&a=2&a#f";
    auto offsets = uripp::detail::parse_offsets(text);
    ASSERT_TRUE(offsets.has_value());
    const pieces value{piece{"="}, piece{"x"}};
    auto rewritten = uripp::detail::rewrite_params(text, *offsets, {}, "a", &value);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->erased, 2U);
    EXPECT_EQ(text, "?a=x&b#f");
    EXPECT_EQ(rewritten->offsets, uripp::detail::parse_offsets(text));
    rewritten = uripp::detail::rewrite_params(text, rewritten->offsets, {}, "b", nullptr);
    ASSERT_TRUE(rewritten.has_value());
    EXPECT_EQ(rewritten->erased, 1U);
    EXPECT_EQ(text, "?a=x#f");
    EXPECT_EQ(error_of(uripp::detail::rewrite_params(text, rewritten->offsets, {}, "a", nullptr)), std::nullopt);
    EXPECT_EQ(text, "#f");
}

} // namespace
