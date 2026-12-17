#include "test_support.hpp"
#include "uripp/charset.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/percent_encoding.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <expected>
#include <iterator>
#include <limits>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::detail::group_generator;
using uripp::detail::group_measure;
using uripp::detail::group_run;
using uripp::detail::path_head_of;
using uripp::detail::piece;
using uripp::detail::piece_list;
using uripp::detail::piece_seq;
using uripp_test::head_facts;

template <class Pieces> auto sources_of(const Pieces& pieces) -> std::vector<std::string_view> {
    std::vector<std::string_view> sources;
    for (const piece& p : pieces) {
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

TEST(detail_piece, a_piece_seq_holds_one_piece_or_refers_to_a_list) {
    EXPECT_TRUE(sources_of(piece_seq{}).empty());

    const piece_seq single = piece{"a"};
    const piece_seq copy = single;
    EXPECT_EQ(sources_of(copy), (std::vector<std::string_view>{"a"}));
    EXPECT_NE(copy.begin(), single.begin());

    const piece_list list{piece{"b"}, piece{":c"}};
    const piece_seq referring{list};
    const piece_seq referring_copy = referring;
    EXPECT_EQ(referring_copy.begin(), list.begin());
    EXPECT_EQ(referring_copy.end(), list.end());
    EXPECT_EQ(head_facts(referring.head()), head_facts(path_head_of("b:c")));
    EXPECT_EQ(head_facts(single.head()), head_facts(path_head_of("a")));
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

TEST(detail_piece, a_piece_is_independent_of_text_it_does_not_read) {
    const std::string text = "s://h/a?q";
    const std::string_view view{text};
    const std::string other = "a";
    EXPECT_FALSE(piece{view.substr(5, 1)}.independent_of(text));
    EXPECT_FALSE(piece{view}.independent_of(view.substr(8)));
    EXPECT_TRUE(piece{other}.independent_of(text));
    EXPECT_TRUE(piece{view.substr(5, 0)}.independent_of(text));
    EXPECT_TRUE(piece{view.substr(0, 4)}.independent_of(view.substr(4)));
    EXPECT_FALSE(piece::encoded(view.substr(5, 1), uripp::path_chars, false).independent_of(text));
    EXPECT_TRUE(piece::encoded(other, uripp::path_chars, false).independent_of(text));
    const std::vector<std::string_view> group{view.substr(5, 1)};
    const group_generator<std::string_view> generator{group.data(), group.size(), uripp::segment_chars, false, false};
    // A generated piece is as independent as it was measured to be.
    EXPECT_TRUE(piece::generated(generator, 1, true).independent_of(text));
    EXPECT_FALSE(piece::generated(generator, 1, false).independent_of(other));
}

TEST(detail_piece, element_text_gives_the_bytes_of_each_text_element) {
    using uripp::detail::element_text;
    std::string text = "abc";
    const std::pmr::string pmr_text = "def";
    EXPECT_EQ(element_text(std::string_view{text}), "abc");
    EXPECT_EQ(element_text(text), "abc");
    EXPECT_EQ(element_text(pmr_text), "def");
    EXPECT_EQ(element_text(static_cast<const char*>(text.c_str())), "abc");
    EXPECT_EQ(element_text(text.data()), "abc");
    EXPECT_EQ(element_text(static_cast<const char*>("")), "");
    EXPECT_EQ(element_text(std::string_view{text}).data(), text.data());
    EXPECT_EQ(element_text(text.data()).data(), text.data());
}

/// What `generator` writes, measured against the empty text.
template <class Element> auto written(const group_generator<Element>& generator) -> std::string {
    const uripp::result<group_measure> measured =
        generator.measure({}, [](std::string_view, group_run) -> uripp::result<void> { return {}; });
    EXPECT_TRUE(measured.has_value());
    std::string out(measured ? measured->length : 0, '?');
    generator.write(out.data(), out.size());
    return out;
}

TEST(detail_piece, a_group_of_segments_writes_them_joined_with_slashes) {
    const std::vector<std::string> group{"a", "b c", "", "%"};
    EXPECT_EQ(written(group_generator<std::string>{group.data(), group.size(), uripp::segment_chars, false, false}),
        "a/b c//%");
    EXPECT_EQ(written(group_generator<std::string>{group.data(), group.size(), uripp::segment_chars, true, false}),
        "a/b%20c//%25");
    EXPECT_EQ(written(group_generator<std::string>{group.data(), 1, uripp::segment_chars, true, false}), "a");
    EXPECT_EQ(written(group_generator<std::string>{group.data(), 0, uripp::segment_chars, true, false}), "");
    const std::array<const char*, 2> pointers{"x", "y/z"};
    EXPECT_EQ(
        written(group_generator<const char*>{pointers.data(), pointers.size(), uripp::segment_chars, true, false}),
        "x/y%2Fz");
}

TEST(detail_piece, a_group_of_parameters_writes_keys_and_values_joined_with_ampersands) {
    using param = std::pair<std::string_view, std::optional<std::string>>;
    const std::vector<param> group{{"a", "1"}, {"b", std::nullopt}, {"", ""}, {"c d", "e+f&"}};
    EXPECT_EQ(written(group_generator<param>{group.data(), group.size(), uripp::param_chars, false, false}),
        "a=1&b&=&c d=e+f&");
    EXPECT_EQ(written(group_generator<param>{group.data(), group.size(), uripp::param_chars, true, true}),
        "a=1&b&=&c+d=e%2Bf%26");
    using plain = std::pair<const std::string, const char*>;
    const std::vector<plain> plain_group{{"k", "v"}};
    EXPECT_EQ(written(group_generator<plain>{plain_group.data(), plain_group.size(), uripp::param_chars, false, false}),
        "k=v");
    const std::vector<uripp::param_view> views = *uripp_test::view_of("?x=1&y&=").params().to_vector();
    EXPECT_EQ(written(group_generator<uripp::param_view>{views.data(), views.size(), uripp::param_chars, false, false}),
        "x=1&y&=");
}

TEST(detail_piece, measuring_checks_each_run_and_stops_at_the_first_error) {
    using param = std::pair<std::string, std::optional<std::string>>;
    const std::vector<param> group{{"a", "1"}, {"b", std::nullopt}, {"c", "bad"}, {"d", "bad"}};
    const group_generator<param> generator{group.data(), group.size(), uripp::param_chars, false, false};
    // measure is noexcept, so the check records into fixed storage rather than allocate.
    std::array<std::pair<std::string_view, group_run>, 8> seen{};
    std::size_t count = 0;
    const auto check = [&seen, &count](std::string_view bytes, group_run kind) noexcept -> uripp::result<void> {
        if (count < seen.size()) {
            seen[count++] = {bytes, kind};
        }
        if (bytes == "bad") {
            return std::unexpected{uripp::error::invalid_character};
        }
        return {};
    };
    EXPECT_EQ(uripp_test::error_of(generator.measure({}, check)), uripp::error::invalid_character);
    const std::vector<std::pair<std::string_view, group_run>> runs(
        seen.begin(), std::next(seen.begin(), static_cast<std::ptrdiff_t>(count)));
    EXPECT_EQ(runs,
        (std::vector<std::pair<std::string_view, group_run>>{{"a", group_run::key}, {"1", group_run::value},
            {"b", group_run::key}, {"c", group_run::key}, {"bad", group_run::value}}));
}

TEST(detail_piece, measuring_finds_the_length_and_whether_a_group_reads_the_text) {
    const std::string text = "s:/a/bc";
    const std::string_view view{text};
    const std::vector<std::string_view> own{"x", view.substr(5, 2)};
    const group_generator<std::string_view> generator{own.data(), own.size(), uripp::segment_chars, true, false};
    const auto accept = [](std::string_view, group_run) -> uripp::result<void> { return {}; };
    const uripp::result<group_measure> against_text = generator.measure(text, accept);
    ASSERT_TRUE(against_text.has_value());
    EXPECT_EQ(against_text->length, 4U);
    EXPECT_FALSE(against_text->independent);
    const uripp::result<group_measure> against_other = generator.measure(view.substr(0, 5), accept);
    ASSERT_TRUE(against_other.has_value());
    EXPECT_TRUE(against_other->independent);
    // Empty elements share no byte with anything.
    const std::vector<std::string_view> empty{view.substr(3, 0)};
    const group_generator<std::string_view> empty_generator{
        empty.data(), empty.size(), uripp::segment_chars, false, false};
    EXPECT_TRUE(empty_generator.measure(text, accept)->independent);
}

TEST(detail_piece, a_group_writes_no_more_than_the_length_it_is_given_and_fills_the_rest_with_spaces) {
    const std::vector<std::string_view> group{"a", "bcd", "e"};
    const group_generator<std::string_view> generator{group.data(), group.size(), uripp::segment_chars, false, false};
    // "a/bcd/e" is 7 bytes: a shorter length stops before the first run that does not fit.
    for (const auto& [length, expected] : std::vector<std::pair<std::size_t, std::string>>{
             {7, "a/bcd/e"}, {9, "a/bcd/e  "}, {6, "a/bcd/"}, {4, "a/  "}, {0, ""}}) {
        std::string out(length + 1, '?');
        generator.write(out.data(), length);
        EXPECT_EQ(out, expected + "?") << length;
    }
}

TEST(detail_piece, the_head_of_a_generated_piece_is_that_of_the_path_it_writes) {
    const std::vector<std::string> texts = uripp_test::all_texts("/: a", 2);
    for (const std::string& first : texts) {
        for (const std::string& second : texts) {
            const std::array<std::string_view, 2> group{first, second};
            for (const bool encode : {false, true}) {
                const group_generator<std::string_view> generator{
                    group.data(), group.size(), uripp::segment_chars, encode, false};
                const std::string path = written(generator);
                const piece_list pieces{piece{""}, piece::generated(generator, path.size(), true)};
                EXPECT_EQ(head_facts(pieces.head()), head_facts(path_head_of(path))) << path;
                std::string out(pieces.length(), '?');
                EXPECT_EQ(pieces.write(out.data()), out.data() + out.size());
                EXPECT_EQ(out, path);
            }
        }
    }
}

} // namespace
