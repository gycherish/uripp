#include "test_support.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::ipv4_address;
using uripp::ipv6_address;
using uripp::parse_ipv4_address;
using uripp::parse_ipv6_address;
using uripp_test::all_texts;
using uripp_test::error_of;
using uripp_test::from_groups;
using uripp_test::random_texts;

using bytes4 = std::array<std::uint8_t, 4>;
using bytes16 = std::array<std::uint8_t, 16>;

static_assert(!std::is_convertible_v<bytes4, ipv4_address> && !std::is_convertible_v<std::uint32_t, ipv4_address>);
static_assert(!std::is_convertible_v<bytes16, ipv6_address> && !std::is_convertible_v<ipv4_address, ipv6_address>);
static_assert(std::is_nothrow_constructible_v<ipv6_address, const ipv4_address&>);
static_assert(
    !std::is_constructible_v<ipv4_address, std::string_view> && !std::is_constructible_v<ipv4_address, const char*>);
static_assert(
    !std::is_constructible_v<ipv6_address, std::string_view> && !std::is_constructible_v<ipv6_address, const char*>);
static_assert(noexcept(parse_ipv4_address("")) && noexcept(parse_ipv6_address("")));

/// The address of a text that must parse.
auto v4(std::string_view text) -> ipv4_address {
    const uripp::result<ipv4_address> address = parse_ipv4_address(text);
    EXPECT_TRUE(address.has_value()) << text;
    return address.value_or(ipv4_address{});
}

auto v6(std::string_view text) -> ipv6_address {
    const uripp::result<ipv6_address> address = parse_ipv6_address(text);
    EXPECT_TRUE(address.has_value()) << text;
    return address.value_or(ipv6_address{});
}

TEST(ip_address, ipv4_default_is_all_zero) {
    EXPECT_EQ(ipv4_address{}.to_bytes(), (bytes4{0, 0, 0, 0}));
    EXPECT_EQ(ipv4_address{}.to_uint(), 0U);
    EXPECT_EQ(ipv4_address{}.to_string(), "0.0.0.0");
}

TEST(ip_address, ipv4_from_bytes_in_network_order) {
    const ipv4_address address{bytes4{192, 0, 2, 1}};
    EXPECT_EQ(address.to_bytes(), (bytes4{192, 0, 2, 1}));
    EXPECT_EQ(address.to_uint(), 0xC0000201U);
    EXPECT_EQ(address.to_string(), "192.0.2.1");
}

TEST(ip_address, ipv4_from_number_with_the_first_byte_most_significant) {
    const ipv4_address loopback{std::uint32_t{0x7F000001}};
    EXPECT_EQ(loopback.to_bytes(), (bytes4{127, 0, 0, 1}));
    EXPECT_EQ(loopback.to_string(), "127.0.0.1");
    for (const std::uint32_t value : {0U, 1U, 0x7F000001U, 0xC0A80001U, 0xFFFFFFFFU, 0x01020304U}) {
        EXPECT_EQ(ipv4_address{value}.to_uint(), value);
    }
}

TEST(ip_address, ipv4_text_has_no_leading_zeros) {
    EXPECT_EQ((ipv4_address{bytes4{255, 255, 255, 255}}.to_string()), "255.255.255.255");
    EXPECT_EQ((ipv4_address{bytes4{10, 0, 100, 9}}.to_string()), "10.0.100.9");
    for (unsigned int b = 0; b < 256; ++b) {
        const auto octet = static_cast<std::uint8_t>(b);
        const std::string text = ipv4_address{bytes4{octet, 0, 0, octet}}.to_string();
        EXPECT_EQ(text, std::to_string(b) + ".0.0." + std::to_string(b));
        EXPECT_EQ(parse_ipv4_address(text), (ipv4_address{bytes4{octet, 0, 0, octet}}));
    }
}

TEST(ip_address, ipv4_compares_as_numbers) {
    const ipv4_address low{std::uint32_t{0x0A0000FF}};
    const ipv4_address high{std::uint32_t{0x0A000100}};
    EXPECT_EQ(low, low);
    EXPECT_NE(low, high);
    EXPECT_LT(low, high);
    EXPECT_EQ(low <=> high, std::strong_ordering::less);
    EXPECT_EQ(high <=> low, std::strong_ordering::greater);
}

TEST(ip_address, ipv4_loopback_is_all_of_127_0_0_0_slash_8) {
    for (const std::string_view text : {"127.0.0.0", "127.0.0.1", "127.1.2.3", "127.255.255.255"}) {
        EXPECT_TRUE(v4(text).is_loopback()) << text;
    }
    for (const std::string_view text : {"126.255.255.255", "128.0.0.0", "0.0.0.0", "1.127.0.1"}) {
        EXPECT_FALSE(v4(text).is_loopback()) << text;
    }
}

TEST(ip_address, ipv4_unspecified_is_only_0_0_0_0) {
    EXPECT_TRUE(ipv4_address{}.is_unspecified());
    EXPECT_TRUE(v4("0.0.0.0").is_unspecified());
    for (const std::string_view text : {"0.0.0.1", "0.0.1.0", "1.0.0.0", "255.255.255.255"}) {
        EXPECT_FALSE(v4(text).is_unspecified()) << text;
    }
}

TEST(ip_address, ipv4_multicast_is_224_0_0_0_slash_4) {
    for (const std::string_view text : {"224.0.0.0", "230.1.2.3", "239.255.255.255"}) {
        EXPECT_TRUE(v4(text).is_multicast()) << text;
    }
    for (const std::string_view text : {"223.255.255.255", "240.0.0.0", "255.255.255.255", "0.0.0.224"}) {
        EXPECT_FALSE(v4(text).is_multicast()) << text;
    }
}

TEST(ip_address, ipv4_loopback_and_multicast_follow_the_first_byte) {
    for (unsigned int b = 0; b < 256; ++b) {
        const ipv4_address address{bytes4{static_cast<std::uint8_t>(b), 9, 9, 9}};
        EXPECT_EQ(address.is_loopback(), b == 127) << b;
        EXPECT_EQ(address.is_multicast(), b >= 224 && b <= 239) << b;
        EXPECT_FALSE(address.is_unspecified()) << b;
    }
}

TEST(ip_address, ipv4_constants) {
    EXPECT_EQ(ipv4_address::any(), ipv4_address{});
    EXPECT_EQ(ipv4_address::any().to_string(), "0.0.0.0");
    EXPECT_EQ(ipv4_address::loopback().to_string(), "127.0.0.1");
    EXPECT_EQ(ipv4_address::loopback().to_uint(), 0x7F000001U);
    EXPECT_EQ(ipv4_address::broadcast().to_string(), "255.255.255.255");
    EXPECT_EQ(ipv4_address::broadcast().to_uint(), 0xFFFFFFFFU);
    EXPECT_TRUE(ipv4_address::any().is_unspecified());
    EXPECT_TRUE(ipv4_address::loopback().is_loopback());
    EXPECT_FALSE(ipv4_address::broadcast().is_multicast());
}

TEST(ip_address, ipv6_default_is_all_zero) {
    EXPECT_EQ(ipv6_address{}.to_bytes(), bytes16{});
    EXPECT_EQ(ipv6_address{}.to_string(), "::");
}

TEST(ip_address, ipv6_holds_its_bytes) {
    bytes16 bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(i * 17);
    }
    EXPECT_EQ(ipv6_address{bytes}.to_bytes(), bytes);
}

TEST(ip_address, ipv6_from_ipv4_is_the_mapped_address) {
    const ipv6_address mapped{v4("192.0.2.1")};
    EXPECT_EQ(mapped.to_bytes(), (bytes16{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 192, 0, 2, 1}));
    EXPECT_TRUE(mapped.is_v4_mapped());
    EXPECT_EQ(mapped.to_string(), "::ffff:192.0.2.1");
    EXPECT_EQ(mapped, v6("::FFFF:192.0.2.1"));
    for (const std::uint32_t value : {0U, 1U, 0x7F000001U, 0xC0A80001U, 0xFFFFFFFFU}) {
        const ipv4_address address{value};
        const ipv6_address from{address};
        EXPECT_TRUE(from.is_v4_mapped()) << value;
        EXPECT_EQ(from.to_string(), "::ffff:" + address.to_string());
        EXPECT_EQ(parse_ipv6_address(from.to_string()), from);
    }
    EXPECT_FALSE(ipv6_address{ipv4_address::loopback()}.is_loopback());
    EXPECT_FALSE(ipv6_address{ipv4_address::any()}.is_unspecified());
}

TEST(ip_address, ipv6_compares_byte_by_byte) {
    const ipv6_address a = from_groups({0, 0, 0, 0, 0, 0, 0, 0xFFFF});
    const ipv6_address b = from_groups({0, 0, 0, 0, 0, 0, 1, 0});
    EXPECT_LT(a, b);
    EXPECT_EQ(a <=> a, std::strong_ordering::equal);
    EXPECT_NE(a, b);
}

TEST(ip_address, ipv6_text_follows_rfc_5952) {
    const std::vector<std::pair<std::array<std::uint16_t, 8>, std::string_view>> cases{
        {{0, 0, 0, 0, 0, 0, 0, 0}, "::"},
        {{0, 0, 0, 0, 0, 0, 0, 1}, "::1"},
        {{0x2001, 0xDB8, 0, 0, 1, 0, 0, 1}, "2001:db8::1:0:0:1"},
        {{0x2001, 0xDB8, 0, 1, 1, 1, 1, 1}, "2001:db8:0:1:1:1:1:1"},
        {{0, 0, 0, 0, 0, 0xFFFF, 0xC000, 0x201}, "::ffff:192.0.2.1"},
        {{0, 0, 0, 0, 0, 0, 0xC000, 0x201}, "::c000:201"},
        {{1, 0, 0, 0, 0, 0, 0, 0}, "1::"},
        {{1, 0, 0, 2, 0, 0, 0, 3}, "1:0:0:2::3"},
        {{1, 0, 2, 3, 4, 5, 6, 7}, "1:0:2:3:4:5:6:7"},
        {{0, 1, 2, 3, 4, 5, 6, 0}, "0:1:2:3:4:5:6:0"},
        {{0, 0, 1, 0, 0, 0, 1, 0}, "0:0:1::1:0"},
        {{0x2001, 0xDB8, 0, 0, 0, 0, 0, 1}, "2001:db8::1"},
        {{0xFE80, 0, 0, 0, 0xABCD, 0xEF, 0x12, 0x3456}, "fe80::abcd:ef:12:3456"},
        {{0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF}, "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff"},
        {{0, 0, 0, 0, 0, 0xFFFF, 0, 0}, "::ffff:0.0.0.0"},
        {{0, 0, 0, 0, 1, 0xFFFF, 0xC000, 0x201}, "::1:ffff:c000:201"},
        {{0, 0, 0, 0, 0, 0xFFFE, 0xC000, 0x201}, "::fffe:c000:201"},
    };
    for (const auto& [groups, text] : cases) {
        EXPECT_EQ(from_groups(groups).to_string(), text);
        EXPECT_EQ(parse_ipv6_address(text), from_groups(groups)) << text;
    }
}

TEST(ip_address, ipv6_text_is_at_most_39_bytes) {
    EXPECT_EQ(from_groups({0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x7777, 0x8888}).to_string().size(), 39U);
    EXPECT_EQ(from_groups({0, 0, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF}).to_string(), "::ffff:255.255.255.255");
}

TEST(ip_address, ipv6_loopback_is_only_1) {
    EXPECT_TRUE(v6("::1").is_loopback());
    EXPECT_TRUE(v6("0:0:0:0:0:0:0:1").is_loopback());
    EXPECT_TRUE(v6("::0.0.0.1").is_loopback());
    for (const std::string_view text : {"::ffff:127.0.0.1", "::ffff:0.0.0.1", "::2", "::", "1::", "::1:0"}) {
        EXPECT_FALSE(v6(text).is_loopback()) << text;
    }
}

TEST(ip_address, ipv6_unspecified_is_only_double_colon) {
    EXPECT_TRUE(ipv6_address{}.is_unspecified());
    EXPECT_TRUE(v6("0:0:0:0:0:0:0:0").is_unspecified());
    for (const std::string_view text : {"::ffff:0.0.0.0", "::1", "1::", "::0.0.0.1"}) {
        EXPECT_FALSE(v6(text).is_unspecified()) << text;
    }
}

TEST(ip_address, ipv6_v4_mapped_is_ffff_0_0_slash_96) {
    for (const std::string_view text :
        {"::ffff:127.0.0.1", "::ffff:0.0.0.0", "::FFFF:255.255.255.255", "0:0:0:0:0:ffff:c000:201", "::ffff:1:2"}) {
        EXPECT_TRUE(v6(text).is_v4_mapped()) << text;
    }
    for (const std::string_view text : {"::1.2.3.4", "::fffe:1.2.3.4", "0:0:0:0:1:ffff:102:304", "64:ff9b::1.2.3.4",
             "1::ffff:1.2.3.4", "::ffff", "ffff::", "::ffff:0:0:0", "::"}) {
        EXPECT_FALSE(v6(text).is_v4_mapped()) << text;
    }
}

TEST(ip_address, ipv6_loopback_constant) {
    EXPECT_EQ(ipv6_address::loopback(), v6("::1"));
    EXPECT_EQ(ipv6_address::loopback().to_string(), "::1");
    EXPECT_TRUE(ipv6_address::loopback().is_loopback());
    EXPECT_FALSE(ipv6_address::loopback().is_unspecified());
}

TEST(ip_address, parse_ipv4_address_takes_only_a_whole_ipv4_text) {
    EXPECT_EQ(parse_ipv4_address("192.0.2.1"), ipv4_address{std::uint32_t{0xC0000201}});
    EXPECT_EQ(parse_ipv4_address("0.0.0.0"), ipv4_address::any());
    EXPECT_EQ(parse_ipv4_address("255.255.255.255"), ipv4_address::broadcast());
    for (const std::string_view text :
        {"::1", "::ffff:192.0.2.1", "FE80::A", "", "1.2.3", "1.2.3.4.5", "01.2.3.4", "1.2.3.256", "0x7f.0.0.1",
            "2130706433", " 1.2.3.4", "1.2.3.4 ", "1.2.3.4:80", "[::1]", "::1 ", "fe80::1%eth0", "fe80::1%25eth0"}) {
        EXPECT_EQ(error_of(parse_ipv4_address(text)), error::invalid_ip_literal) << text;
    }
}

TEST(ip_address, parse_ipv6_address_takes_only_a_whole_ipv6_text) {
    EXPECT_EQ(parse_ipv6_address("::1"), ipv6_address::loopback());
    EXPECT_EQ(parse_ipv6_address("::ffff:192.0.2.1"), from_groups({0, 0, 0, 0, 0, 0xFFFF, 0xC000, 0x201}));
    EXPECT_EQ(parse_ipv6_address("FE80::A"), from_groups({0xFE80, 0, 0, 0, 0, 0, 0, 0xA}));
    for (const std::string_view text : {"192.0.2.1", "0.0.0.0", "255.255.255.255", "", "1.2.3", "1.2.3.4.5", "01.2.3.4",
             "1.2.3.256", "0x7f.0.0.1", "2130706433", " 1.2.3.4", "1.2.3.4 ", "1.2.3.4:80", "[::1]", "::1 ", " ::1",
             "fe80::1%eth0", "fe80::1%25eth0", "1::2::3", "12345::"}) {
        EXPECT_EQ(error_of(parse_ipv6_address(text)), error::invalid_ip_literal) << text;
    }
}

TEST(ip_address, parse_fails_on_long_texts) {
    const std::string digits(1'000'000, '1');
    EXPECT_EQ(error_of(parse_ipv4_address(digits)), error::invalid_ip_literal);
    EXPECT_EQ(error_of(parse_ipv6_address(digits)), error::invalid_ip_literal);
    const std::string spaces(1'000'000, ' ');
    EXPECT_EQ(error_of(parse_ipv4_address("1.2.3.4" + spaces)), error::invalid_ip_literal);
    EXPECT_EQ(error_of(parse_ipv6_address("::1" + spaces)), error::invalid_ip_literal);
}

TEST(ip_address, parse_succeeds_exactly_when_the_text_makes_an_ip_host) {
    std::vector<std::string> texts = all_texts("01.:a", 6);
    const std::vector<std::string> more =
        random_texts({"0", "1", "25", "255", "256", "01", "a", "ffff", "FFFF", "12345", ".", ":",
                         "::", "::ffff:", "1.2.3.4", "%", "[", "]", "/", "@", "v1"},
            12, 4000);
    texts.insert(texts.end(), more.begin(), more.end());
    // The generated texts hold few complete addresses, and which depends on the standard library's random
    // distributions, so the branches for IPv4 and IPv4-mapped addresses get fixed texts too.
    for (const char* fixed : {"0.0.0.0", "1.2.3.4", "127.0.0.1", "255.255.255.255", "::ffff:1.2.3.4", "::FFFF:0.0.0.0",
             "::ffff:255.255.255.255", "0:0:0:0:0:ffff:127.0.0.1", "::ffff:102:304", "::1.2.3.4", "::fffe:1.2.3.4"}) {
        texts.emplace_back(fixed);
    }
    std::size_t mapped = 0;
    for (const std::string& text : texts) {
        const std::string authority = "//" + text;
        const auto as_host = uripp::parse(authority);
        const bool ipv4_host =
            as_host.has_value() && as_host->host_kind() == host_kind::ipv4 && as_host->host() == text;
        const uripp::result<ipv4_address> ipv4 = parse_ipv4_address(text);
        EXPECT_EQ(ipv4.has_value(), ipv4_host) << text;
        if (ipv4.has_value() && ipv4_host) {
            EXPECT_EQ(as_host->host_ipv4(), *ipv4) << text;
            EXPECT_EQ(ipv4->to_string(), text);
        }

        const std::string literal = "//[" + text + "]";
        const auto as_literal = uripp::parse(literal);
        const bool ipv6_host =
            as_literal.has_value() && as_literal->host_kind() == host_kind::ipv6 && as_literal->host_address() == text;
        const uripp::result<ipv6_address> ipv6 = parse_ipv6_address(text);
        EXPECT_EQ(ipv6.has_value(), ipv6_host) << text;
        if (ipv6.has_value() && ipv6_host) {
            EXPECT_EQ(as_literal->host_ipv6(), *ipv6) << text;
            EXPECT_EQ(parse_ipv6_address(ipv6->to_string()), *ipv6) << text;
            if (ipv6->is_v4_mapped()) {
                const bytes16 bytes = ipv6->to_bytes();
                const ipv4_address last{bytes4{bytes[12], bytes[13], bytes[14], bytes[15]}};
                EXPECT_EQ(ipv6_address{last}, *ipv6) << text;
                ++mapped;
            }
        }
    }
    EXPECT_GE(mapped, 5U);
}

} // namespace
