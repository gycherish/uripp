#include "test_support.hpp"
#include "uripp/detail/ip_parse.hpp"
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
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::detail::host_address_kind;
using uripp::detail::parse_ipv4;
using uripp::detail::parse_ipv6;
using uripp::detail::parse_ipvfuture;
using uripp_test::all_texts;
using uripp_test::error_of;
using uripp_test::from_groups;
using uripp_test::random_texts;
using uripp_test::rfc_is_ipv4_address;
using uripp_test::rfc_is_ipv6_address;

using bytes4 = std::array<std::uint8_t, 4>;
using bytes16 = std::array<std::uint8_t, 16>;

auto octets(const std::array<std::uint16_t, 8>& groups) -> bytes16 { return from_groups(groups).to_bytes(); }

/// Checks parse_ipv6 against the reference: the same verdict; a valid address round-trips through its text, and an
/// invalid one is invalid_ip_literal.
auto check_ipv6_against_reference(std::string_view text) -> void {
    const auto parsed = parse_ipv6(text);
    const bool valid = rfc_is_ipv6_address(text);
    ASSERT_EQ(parsed.has_value(), valid) << text;
    if (valid) {
        EXPECT_EQ(parse_ipv6(uripp::ipv6_address{*parsed}.to_string()), *parsed) << text;
        return;
    }
    EXPECT_EQ(parsed.error(), error::invalid_ip_literal) << text;
}

TEST(detail_ip_parse, scan_dec_octet_reads_0_to_255_without_a_leading_zero) {
    using end_and_value = std::pair<std::size_t, int>;
    const auto scan = [](std::string_view text, std::size_t pos) -> std::optional<end_and_value> {
        const uripp::detail::dec_octet_scan octet = uripp::detail::scan_dec_octet(text, pos);
        if (!octet.ok) {
            return std::nullopt;
        }
        return end_and_value{octet.pos, octet.value};
    };
    EXPECT_EQ(scan("0", 0), (end_and_value{1, 0}));
    EXPECT_EQ(scan("255.1", 0), (end_and_value{3, 255}));
    EXPECT_EQ(scan("1.25x", 2), (end_and_value{4, 25}));
    EXPECT_EQ(scan("199", 0), (end_and_value{3, 199}));
    EXPECT_EQ(scan("256", 0), std::nullopt);
    EXPECT_EQ(scan("1000", 0), std::nullopt);
    EXPECT_EQ(scan("01", 0), std::nullopt);
    EXPECT_EQ(scan("a1", 0), std::nullopt);
    EXPECT_EQ(scan("1", 1), std::nullopt);
}

TEST(detail_ip_parse, parse_ipv4_accepts_four_dec_octets) {
    EXPECT_EQ(parse_ipv4("0.0.0.0"), (bytes4{0, 0, 0, 0}));
    EXPECT_EQ(parse_ipv4("127.0.0.1"), (bytes4{127, 0, 0, 1}));
    EXPECT_EQ(parse_ipv4("255.255.255.255"), (bytes4{255, 255, 255, 255}));
    EXPECT_EQ(parse_ipv4("249.250.199.200"), (bytes4{249, 250, 199, 200}));
}

TEST(detail_ip_parse, parse_ipv4_rejects_other_forms_as_host_names) {
    for (const std::string_view text : {"0x7f.1", "0177.0.0.1", "2130706433", "1.2.3.04", "1.2.3.4.5", "256.1.1.1",
             "1.2.3.256", "1.2.3", "", ".", "1..2.3", "1.2.3.4.", ".1.2.3.4", "1.2.3.-1", "01.2.3.4", "1.2.3.00",
             "1.2.3.4 ", " 1.2.3.4", "1.2.3.1000", "1.2.3.a", "localhost", "1.2.3.4:80", "1,2,3,4"}) {
        EXPECT_EQ(parse_ipv4(text), std::nullopt) << text;
    }
}

TEST(detail_ip_parse, parse_ipv4_agrees_with_the_reference_grammar) {
    std::vector<std::string> texts = all_texts("012.", 7);
    const std::vector<std::string> more = random_texts(
        {"0", "1", "2", "5", "9", "25", "255", "256", "249", "199", "200", "300", "01", ".", "a"}, 9, 4000);
    texts.insert(texts.end(), more.begin(), more.end());
    for (const std::string& text : texts) {
        EXPECT_EQ(parse_ipv4(text).has_value(), rfc_is_ipv4_address(text)) << text;
    }
}

TEST(detail_ip_parse, parse_ipv6_accepts_valid_cases) {
    EXPECT_EQ(parse_ipv6("::"), bytes16{});
    EXPECT_EQ(parse_ipv6("::1"), octets({0, 0, 0, 0, 0, 0, 0, 1}));
    EXPECT_EQ(parse_ipv6("1::"), octets({1, 0, 0, 0, 0, 0, 0, 0}));
    EXPECT_EQ(parse_ipv6("1:2:3:4:5:6:7::"), octets({1, 2, 3, 4, 5, 6, 7, 0}));
    EXPECT_EQ(parse_ipv6("::1:2:3:4:5:6:7"), octets({0, 1, 2, 3, 4, 5, 6, 7}));
    EXPECT_EQ(parse_ipv6("1:2:3:4:5:6:7:8"), octets({1, 2, 3, 4, 5, 6, 7, 8}));
    EXPECT_EQ(parse_ipv6("::ffff:192.0.2.1"), octets({0, 0, 0, 0, 0, 0xFFFF, 0xC000, 0x201}));
    EXPECT_EQ(parse_ipv6("1:2:3:4:5:6:1.2.3.4"), octets({1, 2, 3, 4, 5, 6, 0x102, 0x304}));
    EXPECT_EQ(parse_ipv6("1:2:3:4:5::1.2.3.4"), octets({1, 2, 3, 4, 5, 0, 0x102, 0x304}));
    EXPECT_EQ(parse_ipv6("FE80::A"), octets({0xFE80, 0, 0, 0, 0, 0, 0, 0xA}));
    EXPECT_EQ(parse_ipv6("fe80::a"), parse_ipv6("FE80::A"));
}

TEST(detail_ip_parse, parse_ipv6_accepts_other_valid_forms) {
    EXPECT_EQ(parse_ipv6("0:0::1"), parse_ipv6("::1"));
    EXPECT_EQ(parse_ipv6("2001:0DB8:0000:0000:0000:0000:0000:0001"), octets({0x2001, 0xDB8, 0, 0, 0, 0, 0, 1}));
    EXPECT_EQ(parse_ipv6("1:2::7:8"), octets({1, 2, 0, 0, 0, 0, 7, 8}));
    EXPECT_EQ(parse_ipv6("1:2:3:4:5:6::8"), octets({1, 2, 3, 4, 5, 6, 0, 8}));
    EXPECT_EQ(parse_ipv6("1::3:4:5:6:7:8"), octets({1, 0, 3, 4, 5, 6, 7, 8}));
    EXPECT_EQ(parse_ipv6("::1.2.3.4"), octets({0, 0, 0, 0, 0, 0, 0x102, 0x304}));
    EXPECT_EQ(parse_ipv6("::0.0.0.0"), bytes16{});
    EXPECT_EQ(parse_ipv6("1::255.255.255.255"), octets({1, 0, 0, 0, 0, 0, 0xFFFF, 0xFFFF}));
    EXPECT_EQ(parse_ipv6("aBcD:EfAb::"), octets({0xABCD, 0xEFAB, 0, 0, 0, 0, 0, 0}));
    EXPECT_EQ(parse_ipv6("ffff:ffff:ffff:ffff:ffff:ffff:255.255.255.255"),
        octets({0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF}));
}

TEST(detail_ip_parse, parse_ipv6_rejects_invalid_cases) {
    for (const std::string_view text :
        {":1", ":::", "1:2", "1:2:3:4:5:6:7:8:9", "1::2:3:4:5:6:7:8", "1::2::3", "1:2:3:4:5:6:7::8",
            "1:2:3:4:5:6:7::8:9", "1:2:3:4:5:6:7::1.2.3.4", "12345::", "1.2.3.4", "1:2:3:4:5:6::1.2.3.4", "::01.2.3.4",
            "::1.2.3.04", "::1.2.3.256", "::1.2.3", "::1.2.3.4:5", "fe80::1%25eth0"}) {
        EXPECT_EQ(error_of(parse_ipv6(text)), error::invalid_ip_literal) << text;
    }
}

TEST(detail_ip_parse, parse_ipv6_rejects_text_that_stops_early) {
    for (const std::string_view text : {"", ":", "1:", "1:2:3:4:5:6:7", "::1.", "1:2:3:4:5:6:7:"}) {
        EXPECT_EQ(error_of(parse_ipv6(text)), error::invalid_ip_literal) << text;
    }
}

TEST(detail_ip_parse, parse_ipv6_rejects_other_invalid_texts) {
    for (const std::string_view text : {"1:2:3:4:5:6:7:8::", "1::2:3:4:5:6:7::", "1:::", "g::", "1g", "::ab.1.2.3",
             "::1234.1.2.3", "1:2:3:4:5:6:7:1.2.3.4", "::1.2..3", "::1.2.3.4.5", "::1.2.3.1000", "[::1]", "::1]"}) {
        EXPECT_EQ(error_of(parse_ipv6(text)), error::invalid_ip_literal) << text;
    }
}

TEST(detail_ip_parse, parse_ipv6_agrees_with_the_reference_grammar) {
    std::vector<std::string> texts = all_texts("01a:.", 5);
    const std::vector<std::string> more =
        random_texts({"0", "1", "a", "F", "ff", "ffff", "1234", "12345", "00", "01", "0000", ":", "::", ".", "1.2.3.4",
                         "255", "256", "25", "0.0", "%", "g", "]", "1:", "1::"},
            18, 4000);
    texts.insert(texts.end(), more.begin(), more.end());
    for (const std::string& text : texts) {
        check_ipv6_against_reference(text);
    }
}

TEST(detail_ip_parse, parse_ipv6_agrees_with_the_reference_on_full_length_addresses) {
    // Every split of up to 8 groups around an optional "::", with and without a trailing IPv4 address.
    std::vector<std::string> texts;
    for (std::size_t before = 0; before <= 9; ++before) {
        for (std::size_t after = 0; after <= 9; ++after) {
            for (const bool gap : {false, true}) {
                for (const bool ipv4 : {false, true}) {
                    std::string text;
                    for (std::size_t i = 0; i < before; ++i) {
                        text += (i == 0 ? "" : ":") + std::to_string(i + 1);
                    }
                    if (gap) {
                        text += "::";
                    } else if (before > 0 && after > 0) {
                        text += ":";
                    }
                    for (std::size_t i = 0; i < after; ++i) {
                        text += (i == 0 ? "" : ":") + std::string{"abcdef12a"}.substr(i, 1);
                    }
                    if (ipv4) {
                        text += (after > 0 || (!gap && before > 0)) ? ":1.2.3.4" : "1.2.3.4";
                    }
                    texts.push_back(text);
                }
            }
        }
    }
    for (const std::string& text : texts) {
        check_ipv6_against_reference(text);
    }
}

TEST(detail_ip_parse, parse_ipvfuture_splits_version_and_address) {
    const auto simple = parse_ipvfuture("v1.x");
    ASSERT_TRUE(simple.has_value());
    EXPECT_EQ(simple->version, "1");
    EXPECT_EQ(simple->address, "x");

    const auto upper = parse_ipvfuture("VaF0.a:b.c");
    ASSERT_TRUE(upper.has_value());
    EXPECT_EQ(upper->version, "aF0");
    EXPECT_EQ(upper->address, "a:b.c");

    const auto every = parse_ipvfuture("v1.azAZ09-._~!$&'()*+,;=:");
    ASSERT_TRUE(every.has_value());
    EXPECT_EQ(every->address, "azAZ09-._~!$&'()*+,;=:");
}

TEST(detail_ip_parse, parse_ipvfuture_refers_to_the_input_text) {
    constexpr std::string_view text = "v12.addr";
    const auto parts = parse_ipvfuture(text);
    ASSERT_TRUE(parts.has_value());
    EXPECT_EQ(parts->version.data(), text.data() + 1);
    EXPECT_EQ(parts->address.data(), text.data() + 4);
}

TEST(detail_ip_parse, parse_ipvfuture_rejects_invalid_texts) {
    for (const std::string_view text : {"", "x1.a", "1.a", "v", "v.a", "vg.a", "v1", "v1x.a", "v1:a", "v1.", "v1.a%41",
             "v1.a/b", "v1.a]", "v1.[", "v1.a b"}) {
        EXPECT_EQ(error_of(parse_ipvfuture(text)), error::invalid_ip_literal) << text;
    }
}

TEST(detail_ip_parse, host_address_kind_recognizes_ipv6_and_ipv4) {
    for (const std::string_view text : {"::1", "2001:DB8::1", "::ffff:192.0.2.1", "1:2:3:4:5:6:7:8"}) {
        EXPECT_EQ(host_address_kind(text), host_kind::ipv6) << text;
    }
    for (const std::string_view text : {"192.0.2.1", "0.0.0.0", "255.255.255.255"}) {
        EXPECT_EQ(host_address_kind(text), host_kind::ipv4) << text;
    }
}

TEST(detail_ip_parse, host_address_kind_takes_any_other_text_as_a_name) {
    for (const std::string_view text : {"", "example.com", "1.2.3.04", "0x7f.0.0.1", "2130706433", "1.2.3"}) {
        EXPECT_EQ(host_address_kind(text), host_kind::name) << text;
    }
}

TEST(detail_ip_parse, host_address_kind_takes_ipvfuture_text_as_a_name) {
    for (const std::string_view text : {"va.gov", "vc.ru", "v2.example.com", "v1.x", "V1.x"}) {
        EXPECT_TRUE(parse_ipvfuture(text).has_value()) << text;
        EXPECT_EQ(host_address_kind(text), host_kind::name) << text;
    }
}

TEST(detail_ip_parse, host_address_kind_takes_bracketed_zoned_or_ported_text_as_a_name) {
    for (const std::string_view text : {"[::1]", "[v1.x]", "fe80::1%eth0", "fe80::1%25eth0", "1.2.3.4:80", " ::1"}) {
        EXPECT_EQ(host_address_kind(text), host_kind::name) << text;
    }
}

TEST(detail_ip_parse, host_address_kind_agrees_with_the_parse_functions) {
    std::vector<std::string> texts = all_texts("01.:v", 6);
    const std::vector<std::string> more = random_texts(
        {"0", "1", "a", "f", "v", "V", "ffff", "255", "256", ".", ":", "::", "1.2.3.4", "%", "[", "]", "x"}, 12, 4000);
    texts.insert(texts.end(), more.begin(), more.end());
    for (const std::string& text : texts) {
        const host_kind kind = host_address_kind(text);
        EXPECT_EQ(kind == host_kind::ipv6, parse_ipv6(text).has_value()) << text;
        EXPECT_EQ(kind == host_kind::ipv4, parse_ipv4(text).has_value()) << text;
        EXPECT_TRUE(kind == host_kind::ipv6 || kind == host_kind::ipv4 || kind == host_kind::name) << text;
    }
}

} // namespace
