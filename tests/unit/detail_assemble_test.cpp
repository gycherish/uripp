#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::error;
using uripp::detail::component;
using uripp::detail::component_extents;
using uripp::detail::group_generator;
using uripp::detail::piece;
using uripp::detail::piece_list;
using uripp::detail::piece_seq;
using uripp::detail::uri_parts;
using uripp_test::error_of;
using uripp_test::parsed_offsets;

auto extents_of_parse(std::string_view text) -> component_extents {
    return uripp::detail::extents_of(parsed_offsets(text), text.size());
}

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
                parts.host = {piece{"h"}};
                expected += "h";
                if ((mask & 8) != 0) {
                    parts.port = piece{"8"};
                    expected += ":8";
                }
            }
            expected += uripp::detail::legality_prefix((mask & 1) != 0, parts.has_authority, path);
            expected += path;
            if ((mask & 16) != 0) {
                parts.query = piece{"q"};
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
        .host = {piece{""}},
        .port = piece{""},
        .path = {},
        .query = piece_seq{},
        .fragment = piece{""}};
    const auto concatenated = uripp::detail::concat(parts);
    EXPECT_EQ(concatenated.text, "://:@:?#");
    EXPECT_EQ(concatenated.components[uripp::detail::extent_index(component::user)],
        (uripp::detail::text_range{.begin = 3, .end = 3}));
}

TEST(detail_assemble, a_uri_from_parts_takes_their_text) {
    const piece_list path{piece{"a"}, piece{"/"}, piece::encoded("b c", uripp::path_chars, false)};
    const piece_list query{piece{"x=1"}, piece{"&"}, piece{"y"}};
    const uri_parts parts{.scheme = piece{"http"},
        .has_authority = true,
        .host = {piece::encoded("\xC3\xA9t\xC3\xA9", uripp::host_name_chars, false)},
        .path = piece_seq{path},
        .query = piece_seq{query}};
    const auto assembled = uripp::detail::assemble(parts);
    ASSERT_TRUE(assembled.has_value());
    EXPECT_EQ(assembled->text, "http://%C3%A9t%C3%A9/a/b%20c?x=1&y");
    const auto value = uripp::detail::access::construct<uripp::uri>(assembled->text, assembled->offsets);
    EXPECT_TRUE(uripp_test::consistent(value));
    EXPECT_EQ(value.host_kind(), uripp::host_kind::name);
}

TEST(detail_assemble, write_layout_writes_into_the_capacity_it_finds) {
    const piece_list path{piece{"a"}, piece::encoded(" ", uripp::path_chars, false)};
    const uri_parts parts{.scheme = piece{"s"}, .path = piece_seq{path}};
    const uripp::detail::layout plan{parts};
    std::string out;
    out.reserve(100);
    const char* const buffer = out.data();
    uripp::detail::write_layout(out, plan);
    EXPECT_EQ(out, "s:a%20");
    EXPECT_EQ(out.data(), buffer);
}

TEST(detail_assemble, parse_assembled_gives_the_table_of_the_text) {
    for (const std::string_view text : {"", "s:", "//u:p@h:1/a?q#f", "./a:b"}) {
        const auto offsets = uripp::detail::parse_assembled(text, extents_of_parse(text));
        EXPECT_EQ(offsets, uripp::detail::parse_offsets(text)) << text;
    }
}

TEST(detail_assemble, reparse_in_place_keeps_text_that_parses) {
    std::string text = "s://h/p?q";
    const auto offsets = uripp::detail::reparse_in_place(text, extents_of_parse(text));
    EXPECT_EQ(offsets, uripp::detail::parse_offsets("s://h/p?q"));
    EXPECT_EQ(text, "s://h/p?q");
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

TEST(detail_assemble, rewrite_in_new_buffer_lets_the_writer_read_the_old_text) {
    std::string text = "s:a";
    text.shrink_to_fit();
    const std::size_t capacity = text.capacity();
    const std::string expected = "s:a" + std::string(capacity, 'b');
    const auto offsets = uripp::detail::rewrite_in_new_buffer(
        text, expected.size(), extents_of_parse(expected), [&text, capacity](char* buffer) noexcept -> void {
            std::ranges::copy(text, buffer);
            std::fill_n(buffer + text.size(), capacity, 'b');
        });
    EXPECT_EQ(offsets, uripp::detail::parse_offsets(expected));
    EXPECT_EQ(text, expected);
    EXPECT_GE(text.capacity(), capacity + (capacity / 2));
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
        .host = {piece{"longer-host"}},
        .path = {piece{old.substr(5, 5)}},
        .query = piece{"q"},
        .fragment = piece{old.substr(17)}};
    auto offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "s://longer-host/path?q#fragment");
    EXPECT_EQ(text.data(), buffer);
    EXPECT_EQ(text.capacity(), capacity);
    EXPECT_EQ(offsets, uripp::detail::parse_offsets(text));

    // Kept parts out of order: a new buffer, with the same capacity.
    const std::string_view now{text};
    const piece_list swapped{piece{now.substr(16, 4)}, piece{now.substr(4, 1)}};
    parts = uri_parts{.path = piece_seq{swapped}};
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

TEST(detail_assemble, rewrite_writes_a_generated_piece_in_place_only_when_it_reads_no_text) {
    std::string text = "s:/a/b?q";
    text.reserve(100);
    const char* const buffer = text.data();
    const std::string_view old{text};
    const std::vector<std::string_view> group{"x", "yz"};
    const group_generator<std::string_view> generator{group.data(), group.size(), uripp::segment_chars, false, false};
    const piece_list path{piece{"/"}, piece::generated(generator, 4, true), piece{old.substr(2, 2)}};
    uri_parts parts{.scheme = piece{old.substr(0, 1)}, .path = piece_seq{path}, .query = piece{old.substr(7)}};
    auto offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "s:/x/yz/a?q");
    EXPECT_EQ(text.data(), buffer);
    EXPECT_EQ(offsets, uripp::detail::parse_offsets(text));

    // A group that reads the text goes into a new buffer, from which it reads the old text.
    const std::string_view now{text};
    const std::vector<std::string_view> own{now.substr(5, 2), now.substr(3, 1)};
    const group_generator<std::string_view> reading{own.data(), own.size(), uripp::segment_chars, false, false};
    const piece_list reading_path{piece{"/"}, piece::generated(reading, 4, false)};
    parts =
        uri_parts{.scheme = piece{now.substr(0, 1)}, .path = piece_seq{reading_path}, .query = piece{now.substr(10)}};
    offsets = uripp::detail::rewrite(text, parts);
    ASSERT_TRUE(offsets.has_value());
    EXPECT_EQ(text, "s:/yz/x?q");
    EXPECT_NE(text.data(), buffer);
    EXPECT_EQ(offsets, uripp::detail::parse_offsets(text));
}

TEST(detail_assemble, the_parts_and_the_layout_fit_on_the_stack) {
    // Both live on the stack of every change; a change to piece_seq or to the layout shows here.
    RecordProperty("sizeof_uri_parts", static_cast<int>(sizeof(uri_parts)));
    RecordProperty("sizeof_layout", static_cast<int>(sizeof(uripp::detail::layout)));
    EXPECT_LE(sizeof(uri_parts) + sizeof(uripp::detail::layout), 8192U);
}

TEST(detail_assemble, a_result_longer_than_max_length_fails_before_writing) {
    // Sixteen views of one block add up past max_length, so the test allocates only a sixteenth of it.
    const std::string block((uripp::max_length / 16) + 1, '/');
    const piece p{block};
    const piece_list eight{p, p, p, p, p, p, p, p};
    const uri_parts parts{.path = piece_seq{eight}, .query = piece_seq{eight}};
    EXPECT_EQ(error_of(uripp::detail::assemble(parts)), error::result_too_long);
    std::string text = "s:a";
    EXPECT_EQ(error_of(uripp::detail::rewrite(text, parts)), error::result_too_long);
    EXPECT_EQ(text, "s:a");
}

} // namespace
