#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

using uripp::detail::path_head_of;
using uripp::detail::piece;
using uripp::detail::piece_list;
using uripp_test::head_facts;

auto sources_of(const piece_list& list) -> std::vector<std::string_view> {
    std::vector<std::string_view> sources;
    for (const piece& p : list) {
        sources.push_back(p.source());
    }
    return sources;
}

TEST(detail_piece, saturating_add) {
    using uripp::detail::saturating_add;
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    EXPECT_EQ(saturating_add(1, 2), 3U);
    EXPECT_EQ(saturating_add(largest - 1, 1), largest);
    EXPECT_EQ(saturating_add(largest - 1, 2), largest);
    EXPECT_EQ(saturating_add(largest, largest), largest);
}

TEST(detail_piece, a_piece_writes_its_text_or_its_encoding) {
    const piece text{"a b"};
    EXPECT_EQ(text.length(), 3U);
    EXPECT_FALSE(text.is_encoded());
    EXPECT_EQ(text.source(), "a b");
    std::string out(3, '?');
    EXPECT_EQ(text.write(out.data()), out.data() + 3);
    EXPECT_EQ(out, "a b");

    const piece encoded = piece::encoded("a b+%", uripp::query_chars, true);
    EXPECT_EQ(encoded.length(), 9U);
    EXPECT_TRUE(encoded.is_encoded());
    EXPECT_EQ(encoded.source(), "a b+%");
    out.assign(9, '?');
    EXPECT_EQ(encoded.write(out.data()), out.data() + 9);
    EXPECT_EQ(out, uripp::encode("a b+%", uripp::query_chars, {.space_as_plus = true}));
    EXPECT_EQ(out, "a+b%2B%25");

    EXPECT_EQ(piece{}.length(), 0U);
    EXPECT_EQ((piece_list{piece{"ab"}, piece::encoded(" ", uripp::path_chars, false), piece{}}.length()), 5U);
    EXPECT_EQ((piece_list{piece{"ab"}, piece{"c"}}.count()), 2U);
}

TEST(detail_piece, a_piece_list_writes_its_pieces_in_order) {
    const piece_list list{piece{"a"}, piece::encoded("b c", uripp::path_chars, false), piece{}, piece{"/d"}};
    std::string out(list.length(), '?');
    EXPECT_EQ(list.write(out.data()), out.data() + out.size());
    EXPECT_EQ(out, "ab%20c/d");
}

TEST(detail_piece, push_back_and_append_add_at_the_end) {
    piece_list list{piece{"a"}};
    list.push_back(piece{"b"});
    list.append(piece_list{piece{"c"}, piece{"d"}});
    list.append(piece_list{});
    EXPECT_EQ(list.count(), 4U);
    EXPECT_EQ(sources_of(list), (std::vector<std::string_view>{"a", "b", "c", "d"}));

    piece_list full;
    for (std::size_t i = 0; i < piece_list::capacity; ++i) {
        full.push_back(piece{"x"});
    }
    EXPECT_EQ(full.count(), piece_list::capacity);
    EXPECT_EQ(full.length(), piece_list::capacity);
}

TEST(detail_piece, the_head_of_pieces_is_that_of_the_path_they_write) {
    // Each path split into two text pieces at every place, and encoded.
    for (const std::string& path : uripp_test::all_texts("/:a %", 4)) {
        const std::string_view p{path};
        for (std::size_t split = 0; split <= p.size(); ++split) {
            const piece_list two{piece{p.substr(0, split)}, piece{p.substr(split)}};
            EXPECT_EQ(head_facts(two.head()), head_facts(path_head_of(p))) << path << " " << split;
        }
        for (const bool plus : {false, true}) {
            const piece encoded = piece::encoded(p, uripp::path_chars, plus);
            const std::string written = uripp::encode(p, uripp::path_chars, {.space_as_plus = plus});
            EXPECT_EQ(head_facts(piece_list{piece{""}, encoded}.head()), head_facts(path_head_of(written))) << path;
        }
    }
}

} // namespace
