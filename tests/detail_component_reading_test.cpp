#include "test_support.hpp"
#include "uripp/detail/component_reading.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::detail::text_range;
using uripp_test::error_of;
using uripp_test::forbidden_in_decoded_host;
using uripp_test::parsed_offsets;
using uripp_test::percent_encoded;
using uripp_test::port_result;
using uripp_test::port_value;

auto range(std::size_t begin, std::size_t end) -> text_range { return text_range{.begin = begin, .end = end}; }

/// The four combinations of a table, as parts of `text`, in the order target, host and port, origin, resource.
template <class Table> auto combinations(const Table& table, std::string_view text) -> std::array<std::string_view, 4> {
    using namespace uripp::detail;
    const std::size_t n = text.size();
    return {slice(text, target_range(table, n)), slice(text, host_and_port_range(table, n)),
        slice(text, origin_range(table, n)), slice(text, resource_range(table, n))};
}

/// Whether every combination of the table lies in the text, as one that a view does not offer must too.
template <class Table> auto all_in_text(const Table& table, std::size_t n) -> bool {
    using namespace uripp::detail;
    for (const text_range r :
        {target_range(table, n), host_and_port_range(table, n), origin_range(table, n), resource_range(table, n)}) {
        if (r.begin > r.end || r.end > n) {
            return false;
        }
    }
    return true;
}

TEST(detail_component_reading, decode_component_decodes_percent_encodings_and_keeps_plus) {
    EXPECT_EQ(uripp::detail::decode_component("a%20b+c%2F"), "a b+c/");
    EXPECT_EQ(uripp::detail::decode_component(""), "");
}

TEST(detail_component_reading, port_number_of_an_empty_port_is_nothing) {
    EXPECT_EQ(uripp::detail::port_number_of(""), port_result{std::optional<std::uint16_t>{}});
}

TEST(detail_component_reading, port_number_of_allows_leading_zeros) {
    EXPECT_EQ(uripp::detail::port_number_of("0"), port_value(0));
    EXPECT_EQ(uripp::detail::port_number_of("0080"), port_value(80));
    EXPECT_EQ(uripp::detail::port_number_of("00000000065535"), port_value(65535));
}

TEST(detail_component_reading, port_number_of_fails_above_65535_without_overflow) {
    EXPECT_EQ(uripp::detail::port_number_of("65535"), port_value(65535));
    EXPECT_EQ(error_of(uripp::detail::port_number_of("65536")), error::port_out_of_range);
    EXPECT_EQ(error_of(uripp::detail::port_number_of("99999")), error::port_out_of_range);
    EXPECT_EQ(error_of(uripp::detail::port_number_of("100000")), error::port_out_of_range);
    // 2^32 + 80 would wrap to 80 in 32 bits.
    EXPECT_EQ(error_of(uripp::detail::port_number_of("4294967376")), error::port_out_of_range);
    EXPECT_EQ(error_of(uripp::detail::port_number_of(std::string(2000, '9'))), error::port_out_of_range);
}

TEST(detail_component_reading, host_address_of_drops_the_brackets_of_ipv6_and_ipvfuture) {
    constexpr std::string_view ipv6 = "[::1]";
    EXPECT_EQ(uripp::detail::host_address_of(ipv6, host_kind::ipv6), "::1");
    EXPECT_EQ(uripp::detail::host_address_of(ipv6, host_kind::ipv6).data(), ipv6.data() + 1);
    EXPECT_EQ(uripp::detail::host_address_of("[v1.x]", host_kind::ipvfuture), "v1.x");
    EXPECT_EQ(uripp::detail::host_address_of("192.0.2.1", host_kind::ipv4), "192.0.2.1");
    EXPECT_EQ(uripp::detail::host_address_of("h", host_kind::name), "h");
    EXPECT_EQ(uripp::detail::host_address_of("", host_kind::name), "");
    EXPECT_EQ(uripp::detail::host_address_of("", host_kind::none), "");
}

TEST(detail_component_reading, host_ip_functions_follow_the_kind) {
    EXPECT_EQ(
        uripp::detail::host_ipv4_of("192.0.2.1", host_kind::ipv4), uripp::ipv4_address{std::uint32_t{0xC0000201}});
    EXPECT_EQ(uripp::detail::host_ipv4_of("192.0.2.1", host_kind::name), std::nullopt);
    EXPECT_EQ(uripp::detail::host_ipv4_of("", host_kind::none), std::nullopt);
    EXPECT_EQ(uripp::detail::host_ipv6_of("[::1]", host_kind::ipv6), uripp::ipv6_address::loopback());
    const uripp::ipv6_address mapped{uripp::ipv4_address{std::uint32_t{0x01020304}}};
    EXPECT_EQ(uripp::detail::host_ipv6_of("[::ffff:1.2.3.4]", host_kind::ipv6), mapped);
    EXPECT_EQ(uripp::detail::host_ipv6_of("[v1.x]", host_kind::ipvfuture), std::nullopt);
    EXPECT_EQ(uripp::detail::host_ipv6_of("h", host_kind::name), std::nullopt);
    EXPECT_EQ(uripp::detail::host_ipvfuture_of("[::1]", host_kind::ipv6), std::nullopt);
}

TEST(detail_component_reading, host_ipvfuture_of_refers_to_the_host_text) {
    constexpr std::string_view host = "[v1F.a:b]";
    const std::optional<uripp::ipvfuture> parts = uripp::detail::host_ipvfuture_of(host, host_kind::ipvfuture);
    EXPECT_TRUE(parts.has_value() && parts->version == "1F" && parts->address == "a:b");
    EXPECT_TRUE(parts.has_value() && parts->version.data() == host.data() + 2);
    EXPECT_TRUE(parts.has_value() && parts->address.data() == host.data() + 5);
}

TEST(detail_component_reading, decoded_host_of_decodes_a_host_name) {
    EXPECT_EQ(uripp::detail::decoded_host_of("ex%61mple.com", host_kind::name), "example.com");
    EXPECT_EQ(uripp::detail::decoded_host_of("a+b", host_kind::name), "a+b");
    EXPECT_EQ(uripp::detail::decoded_host_of("", host_kind::name), "");
}

TEST(detail_component_reading, decoded_host_of_rejects_each_forbidden_decoded_byte) {
    for (const char c : forbidden_in_decoded_host()) {
        for (const bool upper : {false, true}) {
            const std::string host = "a" + percent_encoded(c, upper) + "b";
            EXPECT_EQ(error_of(uripp::detail::decoded_host_of(host, host_kind::name)), error::delimiter_in_decoded_host)
                << host;
        }
    }
    EXPECT_EQ(uripp::detail::decoded_host_of("a%7Eb%2d", host_kind::name), "a~b-");
}

TEST(detail_component_reading, decoded_host_of_keeps_an_ip_literal_and_a_missing_host) {
    EXPECT_EQ(uripp::detail::decoded_host_of("[::1]", host_kind::ipv6), "[::1]");
    EXPECT_EQ(uripp::detail::decoded_host_of("[v1.a:b]", host_kind::ipvfuture), "[v1.a:b]");
    EXPECT_EQ(uripp::detail::decoded_host_of("192.0.2.1", host_kind::ipv4), "192.0.2.1");
    EXPECT_EQ(uripp::detail::decoded_host_of("", host_kind::none), "");
}

TEST(detail_component_reading, combinations_of_an_offset_table) {
    struct row {
        std::string_view text;
        std::array<std::string_view, 4> expected;
    };
    const std::array<row, 8> rows{{
        {.text = "http://u@h:8/p?q#f", .expected = {"/p?q", "h:8", "http://u@h:8", "/p?q#f"}},
        {.text = "http://h", .expected = {"", "h", "http://h", ""}},
        {.text = "http://h?q#f", .expected = {"?q", "h", "http://h", "?q#f"}},
        {.text = "http://[::1]:/a", .expected = {"/a", "[::1]:", "http://[::1]:", "/a"}},
        {.text = "//h/p", .expected = {"/p", "h", "//h", "/p"}},
        {.text = "file:///x", .expected = {"/x", "", "file://", "/x"}},
        {.text = "mailto:a@b?s#f", .expected = {"a@b?s", "", "", "a@b?s#f"}},
        {.text = "#f", .expected = {"", "", "", "#f"}},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const uripp::detail::offset_table table = parsed_offsets(r.text);
        EXPECT_EQ(combinations(table, r.text), r.expected);
    }
}

TEST(detail_component_reading, combinations_of_an_offset_table_start_where_their_ranges_do) {
    constexpr std::string_view text = "http://u@h:8/p?q#f";
    const uripp::detail::offset_table table = parsed_offsets(text);
    using namespace uripp::detail;
    EXPECT_EQ(target_range(table, text.size()), range(12, 16));
    EXPECT_EQ(host_and_port_range(table, text.size()), range(9, 12));
    EXPECT_EQ(origin_range(table, text.size()), range(0, 12));
    EXPECT_EQ(resource_range(table, text.size()), range(12, 18));
    // A missing combination is empty where its range starts: the origin at the start of the text, the target at the
    // end of the path.
    const offset_table relative = parsed_offsets("a?q");
    EXPECT_EQ(origin_range(relative, 3), range(0, 0));
    const offset_table no_target = parsed_offsets("http://h#f");
    EXPECT_EQ(target_range(no_target, 10), range(8, 8));
}

TEST(detail_component_reading, target_and_resource_of_an_origin_form_are_the_whole_text) {
    for (const std::string_view text : {"/", "/a/b?q=1", "/a?", "/a?b?c", "//evil.com/x", "/a%20b?c%26d"}) {
        SCOPED_TRACE(text);
        const auto table = uripp::detail::parse_origin_form_table(text);
        ASSERT_TRUE(table.has_value());
        using namespace uripp::detail;
        EXPECT_EQ(target_range(*table, text.size()), range(0, text.size()));
        EXPECT_EQ(resource_range(*table, text.size()), range(0, text.size()));
        EXPECT_TRUE(all_in_text(*table, text.size()));
    }
    EXPECT_EQ(uripp::detail::target_range(uripp::detail::origin_form_table{}, 0), range(0, 0));
}

TEST(detail_component_reading, host_and_port_of_an_authority_runs_from_the_host_to_the_end) {
    struct row {
        std::string_view text;
        std::size_t host_begin;
    };
    const std::array<row, 9> rows{{
        {.text = "example.com:443", .host_begin = 0},
        {.text = "127.0.0.1:8080", .host_begin = 0},
        {.text = "[::1]:443", .host_begin = 0},
        {.text = "localhost", .host_begin = 0},
        {.text = "h:", .host_begin = 0},
        {.text = "u@h:1", .host_begin = 2},
        {.text = "u:p@h:80", .host_begin = 4},
        {.text = "a,b", .host_begin = 0},
        {.text = "", .host_begin = 0},
    }};
    for (const row& r : rows) {
        SCOPED_TRACE(r.text);
        const auto table = uripp::detail::parse_authority_table(r.text);
        ASSERT_TRUE(table.has_value());
        EXPECT_EQ(uripp::detail::host_and_port_range(*table, r.text.size()), range(r.host_begin, r.text.size()));
        EXPECT_TRUE(all_in_text(*table, r.text.size()));
    }
    EXPECT_EQ(uripp::detail::host_and_port_range(uripp::detail::authority_table{}, 0), range(0, 0));
}

} // namespace
