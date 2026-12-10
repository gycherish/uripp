#include "test_support.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/ip_address.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::ipv4_address;
using uripp::ipv6_address;
using uripp::detail::parse_ipv4;
using uripp::detail::parse_ipv6;
using uripp_test::from_groups;

using bytes4 = std::array<std::uint8_t, 4>;
using bytes16 = std::array<std::uint8_t, 16>;

TEST(ip_address, ipv4_default_is_all_zero) {
    EXPECT_EQ(ipv4_address{}.bytes(), (bytes4{0, 0, 0, 0}));
    EXPECT_EQ(ipv4_address{}.to_uint(), 0U);
    EXPECT_EQ(ipv4_address{}.to_string(), "0.0.0.0");
}

TEST(ip_address, ipv4_from_bytes_in_network_order) {
    const ipv4_address address{bytes4{192, 0, 2, 1}};
    EXPECT_EQ(address.bytes(), (bytes4{192, 0, 2, 1}));
    EXPECT_EQ(address.to_uint(), 0xC0000201U);
    EXPECT_EQ(address.to_string(), "192.0.2.1");
}

TEST(ip_address, ipv4_from_number_with_the_first_byte_most_significant) {
    const ipv4_address loopback{std::uint32_t{0x7F000001}};
    EXPECT_EQ(loopback.bytes(), (bytes4{127, 0, 0, 1}));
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
        EXPECT_EQ(parse_ipv4(text), (ipv4_address{bytes4{octet, 0, 0, octet}}));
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

TEST(ip_address, ipv6_default_is_all_zero) {
    EXPECT_EQ(ipv6_address{}.bytes(), bytes16{});
    EXPECT_EQ(ipv6_address{}.to_string(), "::");
}

TEST(ip_address, ipv6_holds_its_bytes) {
    bytes16 bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<std::uint8_t>(i * 17);
    }
    EXPECT_EQ(ipv6_address{bytes}.bytes(), bytes);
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
        EXPECT_EQ(parse_ipv6(text), from_groups(groups)) << text;
    }
}

TEST(ip_address, ipv6_text_is_at_most_39_bytes) {
    EXPECT_EQ(from_groups({0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x7777, 0x8888}).to_string().size(), 39U);
    EXPECT_EQ(from_groups({0, 0, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF}).to_string(), "::ffff:255.255.255.255");
}

TEST(ip_address, write_gives_the_text_of_to_string) {
    using uripp::detail::write_ipv4;
    using uripp::detail::write_ipv6;
    for (const std::uint32_t value : {0U, 1U, 0x7F000001U, 0xC0000201U, 0x0A0B0C0DU, 0xFFFFFFFFU}) {
        const ipv4_address address{value};
        std::array<char, 15> out{};
        const char* const end = write_ipv4(address, out.data());
        EXPECT_EQ((std::string_view{out.data(), static_cast<std::size_t>(end - out.data())}), address.to_string());
    }
    for (const auto& groups : std::vector<std::array<std::uint16_t, 8>>{{0, 0, 0, 0, 0, 0, 0, 0},
             {0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x7777, 0x8888}, {0, 0, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF},
             {0x2001, 0xDB8, 0, 0, 1, 0, 0, 1}}) {
        const ipv6_address address = from_groups(groups);
        std::array<char, 39> out{};
        const char* const end = write_ipv6(address, out.data());
        EXPECT_EQ((std::string_view{out.data(), static_cast<std::size_t>(end - out.data())}), address.to_string());
    }
}

} // namespace
