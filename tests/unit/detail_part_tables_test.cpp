#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

namespace {

using uripp::host_kind;
using uripp::detail::access;
using uripp::detail::authority_table;
using uripp::detail::component;
using uripp::detail::origin_form_table;
using uripp::detail::text_range;
using uripp_test::all_components;

auto origin_form(std::uint32_t path_end) -> origin_form_table { return access::construct<origin_form_table>(path_end); }

auto authority(std::uint32_t user_end, std::uint32_t host_begin, std::uint32_t host_end, host_kind kind)
    -> authority_table {
    return access::construct<authority_table>(user_end, host_begin, host_end, kind);
}

auto range(std::size_t begin, std::size_t end) -> text_range { return text_range{.begin = begin, .end = end}; }

/// The component when the table says it exists, or nothing.
template <class Table>
auto component_of(const Table& table, component c, std::string_view text) -> std::optional<std::string_view> {
    if (!table.has(c, text.size())) {
        return std::nullopt;
    }
    return table.slice(c, text);
}

TEST(detail_part_tables, sizes) {
    static_assert(sizeof(origin_form_table) == 4);
    static_assert(sizeof(authority_table) == 16);
}

TEST(detail_part_tables, only_the_default_constructors_are_public) {
    static_assert(std::is_nothrow_default_constructible_v<origin_form_table>);
    static_assert(!std::is_constructible_v<origin_form_table, std::uint32_t>);
    static_assert(std::is_nothrow_default_constructible_v<authority_table>);
    static_assert(!std::is_constructible_v<authority_table, std::uint32_t, std::uint32_t, std::uint32_t, host_kind>);
}

TEST(detail_part_tables, default_origin_form_table_describes_the_empty_text) {
    const origin_form_table empty;
    for (const component c : all_components) {
        EXPECT_EQ(empty.has(c, 0), c == component::path) << static_cast<int>(c);
        EXPECT_EQ(empty.range(c, 0), range(0, 0)) << static_cast<int>(c);
    }
    EXPECT_EQ(empty, origin_form(0));
}

TEST(detail_part_tables, default_authority_table_is_an_empty_host_name) {
    const authority_table empty;
    EXPECT_EQ(empty.host_kind(), host_kind::name);
    for (const component c : all_components) {
        EXPECT_EQ(empty.has(c, 0), c == component::authority || c == component::host) << static_cast<int>(c);
        EXPECT_EQ(empty.range(c, 0), range(0, 0)) << static_cast<int>(c);
    }
    EXPECT_EQ(empty, authority(0, 0, 0, host_kind::name));
}

TEST(detail_part_tables, origin_form_has_a_path_and_maybe_a_query) {
    constexpr std::string_view text = "/a/b?q=1";
    const origin_form_table table = origin_form(4);
    EXPECT_EQ(component_of(table, component::path, text), "/a/b");
    EXPECT_EQ(component_of(table, component::query, text), "q=1");
    EXPECT_EQ(table.range(component::query, text.size()), range(5, 8));

    EXPECT_EQ(component_of(origin_form(2), component::query, "/a?"), "");
    EXPECT_EQ(component_of(origin_form(2), component::query, "/a?b?c"), "b?c");
    EXPECT_EQ(component_of(origin_form(1), component::path, "/"), "/");
    EXPECT_EQ(component_of(origin_form(1), component::query, "/"), std::nullopt);
    EXPECT_EQ(origin_form(1).range(component::query, 1), range(1, 1));
    EXPECT_EQ(component_of(origin_form(12), component::path, "//evil.com/x"), "//evil.com/x");
    EXPECT_EQ(component_of(origin_form(12), component::authority, "//evil.com/x"), std::nullopt);
}

TEST(detail_part_tables, origin_form_puts_missing_components_before_or_after_it) {
    constexpr std::string_view text = "/a?q";
    const origin_form_table table = origin_form(2);
    for (const component c : all_components) {
        if (c == component::path || c == component::query) {
            EXPECT_TRUE(table.has(c, text.size()));
            continue;
        }
        EXPECT_FALSE(table.has(c, text.size())) << static_cast<int>(c);
        EXPECT_TRUE(table.slice(c, text).empty()) << static_cast<int>(c);
        const std::size_t at = c == component::fragment ? text.size() : 0;
        EXPECT_EQ(table.range(c, text.size()), range(at, at)) << static_cast<int>(c);
    }
}

TEST(detail_part_tables, authority_examples) {
    constexpr std::string_view full = "u:p@h:80";
    const authority_table table = authority(1, 4, 5, host_kind::name);
    EXPECT_EQ(component_of(table, component::authority, full), full);
    EXPECT_EQ(component_of(table, component::userinfo, full), "u:p");
    EXPECT_EQ(component_of(table, component::user, full), "u");
    EXPECT_EQ(component_of(table, component::password, full), "p");
    EXPECT_EQ(component_of(table, component::host, full), "h");
    EXPECT_EQ(component_of(table, component::port, full), "80");
    EXPECT_EQ(table.range(component::port, full.size()), range(6, 8));

    const authority_table at_host = authority(0, 1, 2, host_kind::name);
    EXPECT_EQ(component_of(at_host, component::userinfo, "@h"), "");
    EXPECT_EQ(component_of(at_host, component::user, "@h"), "");
    EXPECT_EQ(component_of(at_host, component::password, "@h"), std::nullopt);
    EXPECT_EQ(at_host.range(component::password, 2), range(0, 0));
    EXPECT_EQ(component_of(at_host, component::host, "@h"), "h");

    const authority_table no_password = authority(1, 2, 3, host_kind::name);
    EXPECT_EQ(component_of(no_password, component::userinfo, "u@h"), "u");
    EXPECT_EQ(component_of(no_password, component::password, "u@h"), std::nullopt);
    EXPECT_EQ(no_password.range(component::password, 3), range(1, 1));

    const authority_table empty_password = authority(1, 3, 4, host_kind::name);
    EXPECT_EQ(component_of(empty_password, component::password, "u:@h"), "");
    EXPECT_EQ(empty_password.range(component::password, 4), range(2, 2));

    const authority_table ipv6 = authority(0, 0, 5, host_kind::ipv6);
    EXPECT_EQ(ipv6.host_kind(), host_kind::ipv6);
    EXPECT_EQ(component_of(ipv6, component::userinfo, "[::1]:443"), std::nullopt);
    EXPECT_EQ(component_of(ipv6, component::host, "[::1]:443"), "[::1]");
    EXPECT_EQ(component_of(ipv6, component::port, "[::1]:443"), "443");

    EXPECT_EQ(component_of(authority(0, 0, 1, host_kind::name), component::port, "h:"), "");
    EXPECT_EQ(component_of(authority(0, 0, 1, host_kind::name), component::port, "h"), std::nullopt);
    EXPECT_EQ(authority(0, 0, 1, host_kind::name).range(component::port, 1), range(1, 1));
}

TEST(detail_part_tables, authority_puts_missing_components_before_or_after_it) {
    constexpr std::string_view text = "h:1";
    const authority_table table = authority(0, 0, 1, host_kind::name);
    EXPECT_EQ(table.range(component::scheme, text.size()), range(0, 0));
    for (const component c : {component::userinfo, component::user, component::password}) {
        EXPECT_FALSE(table.has(c, text.size())) << static_cast<int>(c);
        EXPECT_EQ(table.range(c, text.size()), range(0, 0)) << static_cast<int>(c);
    }
    for (const component c : {component::path, component::query, component::fragment}) {
        EXPECT_FALSE(table.has(c, text.size())) << static_cast<int>(c);
        EXPECT_EQ(table.range(c, text.size()), range(3, 3)) << static_cast<int>(c);
        EXPECT_TRUE(table.slice(c, text).empty()) << static_cast<int>(c);
    }
    EXPECT_FALSE(table.has(component::scheme, text.size()));
}

TEST(detail_part_tables, compare_equal_when_every_field_is_equal) {
    EXPECT_EQ(origin_form(3), origin_form(3));
    EXPECT_NE(origin_form(3), origin_form(4));
    EXPECT_EQ(authority(1, 2, 3, host_kind::name), authority(1, 2, 3, host_kind::name));
    EXPECT_NE(authority(1, 2, 3, host_kind::name), authority(1, 2, 3, host_kind::ipv4));
    EXPECT_NE(authority(1, 2, 3, host_kind::name), authority(0, 2, 3, host_kind::name));
    EXPECT_NE(authority(1, 2, 3, host_kind::name), authority(1, 3, 3, host_kind::name));
    EXPECT_NE(authority(1, 2, 3, host_kind::name), authority(1, 2, 4, host_kind::name));
}

} // namespace
