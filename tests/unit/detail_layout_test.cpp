#include "test_support.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::detail::component;
using uripp::detail::component_extents;
using uripp::detail::extent_index;
using uripp::detail::layout;
using uripp::detail::piece;
using uripp::detail::piece_list;
using uripp::detail::piece_seq;
using uripp::detail::text_range;
using uripp::detail::uri_parts;
using uripp_test::view_of;

/// Where in `text` the source of `p` lies.
auto range_in(std::string_view text, const piece& p) -> text_range {
    const std::size_t begin = uripp::detail::offset_in(text, p.source());
    return text_range{.begin = begin, .end = begin + p.source().size()};
}

auto range_in(std::string_view text, const std::optional<piece>& p) -> std::optional<text_range> {
    if (!p) {
        return std::nullopt;
    }
    return range_in(text, *p);
}

auto ranges_in(std::string_view text, const piece_seq& pieces) -> std::vector<text_range> {
    std::vector<text_range> ranges;
    for (const piece& p : pieces) {
        ranges.push_back(range_in(text, p));
    }
    return ranges;
}

auto extents(std::initializer_list<std::pair<component, text_range>> list) -> component_extents {
    component_extents result{};
    for (const auto& [c, range] : list) {
        result[extent_index(c)] = range;
    }
    return result;
}

auto items_of(const layout& plan) -> std::vector<std::pair<std::string_view, std::size_t>> {
    std::vector<std::pair<std::string_view, std::size_t>> items;
    items.reserve(plan.count());
    for (std::size_t k = 0; k < plan.count(); ++k) {
        items.emplace_back(plan[k].content->source(), plan[k].at);
    }
    return items;
}

TEST(detail_layout, parts_of_refers_to_the_components_in_the_text) {
    const uripp::uri_view all = view_of("s://u:p@h:1/a?q#f");
    const uri_parts parts = uripp::detail::parts_of(all);
    const std::string_view text = all.text();
    EXPECT_EQ(range_in(text, parts.scheme), (text_range{.begin = 0, .end = 1}));
    EXPECT_TRUE(parts.has_authority);
    EXPECT_EQ(range_in(text, parts.user), (text_range{.begin = 4, .end = 5}));
    EXPECT_EQ(range_in(text, parts.password), (text_range{.begin = 6, .end = 7}));
    EXPECT_EQ(ranges_in(text, parts.host), (std::vector<text_range>{{.begin = 8, .end = 9}}));
    EXPECT_EQ(range_in(text, parts.port), (text_range{.begin = 10, .end = 11}));
    EXPECT_EQ(ranges_in(text, parts.path), (std::vector<text_range>{{.begin = 11, .end = 13}}));
    EXPECT_TRUE(parts.query.has_value());
    EXPECT_EQ(ranges_in(text, parts.query.value_or(piece_seq{})), (std::vector<text_range>{{.begin = 14, .end = 15}}));
    EXPECT_EQ(range_in(text, parts.fragment), (text_range{.begin = 16, .end = 17}));
}

TEST(detail_layout, parts_of_keeps_empty_components_apart_from_missing_ones) {
    const uripp::uri_view empty = view_of("//@:?#");
    const uri_parts parts = uripp::detail::parts_of(empty);
    const std::string_view text = empty.text();
    EXPECT_FALSE(parts.scheme.has_value());
    EXPECT_TRUE(parts.has_authority);
    EXPECT_EQ(range_in(text, parts.user), (text_range{.begin = 2, .end = 2}));
    EXPECT_FALSE(parts.password.has_value());
    EXPECT_EQ(ranges_in(text, parts.host), (std::vector<text_range>{{.begin = 3, .end = 3}}));
    EXPECT_EQ(range_in(text, parts.port), (text_range{.begin = 4, .end = 4}));
    EXPECT_TRUE(parts.query.has_value());
    EXPECT_EQ(range_in(text, parts.fragment), (text_range{.begin = 6, .end = 6}));

    const uri_parts path_only = uripp::detail::parts_of(view_of("a"));
    EXPECT_FALSE(path_only.scheme.has_value());
    EXPECT_FALSE(path_only.has_authority);
    EXPECT_FALSE(path_only.user.has_value());
    EXPECT_FALSE(path_only.port.has_value());
    EXPECT_FALSE(path_only.query.has_value());
    EXPECT_FALSE(path_only.fragment.has_value());
}

TEST(detail_layout, extents_of_places_each_component_that_exists) {
    const std::string_view all = "s://u:p@h:1/a?q#f";
    EXPECT_EQ(uripp::detail::extents_of(uripp_test::parsed_offsets(all), all.size()),
        extents({{component::scheme, {.begin = 0, .end = 1}}, {component::authority, {.begin = 4, .end = 11}},
            {component::userinfo, {.begin = 4, .end = 7}}, {component::user, {.begin = 4, .end = 5}},
            {component::password, {.begin = 6, .end = 7}}, {component::host, {.begin = 8, .end = 9}},
            {component::port, {.begin = 10, .end = 11}}, {component::path, {.begin = 11, .end = 13}},
            {component::query, {.begin = 14, .end = 15}}, {component::fragment, {.begin = 16, .end = 17}}}));
    EXPECT_EQ(uripp::detail::extents_of(uripp_test::parsed_offsets("a"), 1),
        extents({{component::path, {.begin = 0, .end = 1}}}));
    EXPECT_EQ(uripp::detail::extents_of(uripp::detail::offset_table{}, 0),
        extents({{component::path, {.begin = 0, .end = 0}}}));
}

TEST(detail_layout, places_each_piece_after_the_one_before) {
    const piece_list path{piece{"a"}, piece{"b"}};
    const uri_parts parts{.scheme = piece{"s"},
        .has_authority = true,
        .host = {piece{"h"}},
        .path = piece_seq{path},
        .query = piece{"q"}};
    const layout plan{parts};
    EXPECT_EQ(plan.length(), 10U);
    EXPECT_EQ(items_of(plan),
        (std::vector<std::pair<std::string_view, std::size_t>>{
            {"s", 0}, {":", 1}, {"//", 2}, {"h", 4}, {"/", 5}, {"a", 6}, {"b", 7}, {"?", 8}, {"q", 9}}));
    EXPECT_EQ(plan.extents(),
        extents({{component::scheme, {.begin = 0, .end = 1}}, {component::authority, {.begin = 4, .end = 5}},
            {component::host, {.begin = 4, .end = 5}}, {component::path, {.begin = 5, .end = 8}},
            {component::query, {.begin = 9, .end = 10}}}));
    std::string out(plan.length(), '?');
    plan.write(out.data());
    EXPECT_EQ(out, "s://h/ab?q");
}

TEST(detail_layout, leaves_out_empty_pieces_but_places_empty_components) {
    const piece_list path{piece{""}, piece{"/a"}};
    const uri_parts parts{.has_authority = true, .user = piece{""}, .path = piece_seq{path}, .fragment = piece{""}};
    const layout plan{parts};
    EXPECT_EQ(items_of(plan),
        (std::vector<std::pair<std::string_view, std::size_t>>{{"//", 0}, {"@", 2}, {"/a", 3}, {"#", 5}}));
    EXPECT_EQ(plan.extents(),
        extents({{component::authority, {.begin = 2, .end = 3}}, {component::userinfo, {.begin = 2, .end = 2}},
            {component::user, {.begin = 2, .end = 2}}, {component::host, {.begin = 3, .end = 3}},
            {component::path, {.begin = 3, .end = 5}}, {component::fragment, {.begin = 6, .end = 6}}}));
    std::string out(plan.length(), '?');
    plan.write(out.data());
    EXPECT_EQ(out, "//@/a#");
}

TEST(detail_layout, places_a_host_of_several_pieces) {
    const piece_list host{piece{"["}, piece{"v1.x"}, piece{"]"}};
    const uri_parts parts{.scheme = piece{"s"}, .has_authority = true, .host = piece_seq{host}, .port = piece{"8"}};
    const layout plan{parts};
    EXPECT_EQ(items_of(plan),
        (std::vector<std::pair<std::string_view, std::size_t>>{
            {"s", 0}, {":", 1}, {"//", 2}, {"[", 4}, {"v1.x", 5}, {"]", 9}, {":", 10}, {"8", 11}}));
    EXPECT_EQ(plan.extents(),
        extents({{component::scheme, {.begin = 0, .end = 1}}, {component::authority, {.begin = 4, .end = 12}},
            {component::host, {.begin = 4, .end = 10}}, {component::port, {.begin = 11, .end = 12}},
            {component::path, {.begin = 12, .end = 12}}}));
    std::string out(plan.length(), '?');
    plan.write(out.data());
    EXPECT_EQ(out, "s://[v1.x]:8");
}

} // namespace
