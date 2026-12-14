#include "test_support.hpp"
#include "uripp/detail/ip_format.hpp"
#include "uripp/ip_address.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::ipv4_address;
using uripp::ipv6_address;
using uripp::detail::is_v4_mapped;
using uripp::detail::max_ipv4_text_length;
using uripp::detail::max_ipv6_text_length;
using uripp::detail::write_ipv4;
using uripp::detail::write_ipv6;
using uripp_test::from_groups;

TEST(detail_ip_format, write_gives_the_text_of_to_string) {
    for (const std::uint32_t value : {0U, 1U, 0x7F000001U, 0xC0000201U, 0x0A0B0C0DU, 0xFFFFFFFFU}) {
        const ipv4_address address{value};
        std::array<char, max_ipv4_text_length> out{};
        const char* const end = write_ipv4(address.to_bytes(), out.data());
        EXPECT_EQ((std::string_view{out.data(), end}), address.to_string());
    }
    for (const auto& groups : std::vector<std::array<std::uint16_t, 8>>{{0, 0, 0, 0, 0, 0, 0, 0},
             {0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x7777, 0x8888}, {0, 0, 0, 0, 0, 0xFFFF, 0xFFFF, 0xFFFF},
             {0x2001, 0xDB8, 0, 0, 1, 0, 0, 1}}) {
        const ipv6_address address = from_groups(groups);
        std::array<char, max_ipv6_text_length> out{};
        const char* const end = write_ipv6(address.to_bytes(), out.data());
        EXPECT_EQ((std::string_view{out.data(), end}), address.to_string());
    }
}

TEST(detail_ip_format, the_longest_texts_take_the_maximum_lengths) {
    std::array<char, max_ipv4_text_length> ipv4{};
    EXPECT_EQ(write_ipv4({255, 255, 255, 255}, ipv4.data()), ipv4.data() + ipv4.size());
    std::array<char, max_ipv6_text_length> ipv6{};
    const std::array<std::uint8_t, 16> bytes{
        0x11, 0x11, 0x22, 0x22, 0x33, 0x33, 0x44, 0x44, 0x55, 0x55, 0x66, 0x66, 0x77, 0x77, 0x88, 0x88};
    EXPECT_EQ(write_ipv6(bytes, ipv6.data()), ipv6.data() + ipv6.size());
}

TEST(detail_ip_format, write_hex_group_writes_lowercase_without_leading_zeros) {
    for (const auto& [group, text] : std::vector<std::pair<unsigned int, std::string_view>>{
             {0, "0"}, {0xA, "a"}, {0x10, "10"}, {0xDB8, "db8"}, {0x1000, "1000"}, {0xFFFF, "ffff"}}) {
        std::array<char, 4> out{};
        const char* const end = uripp::detail::write_hex_group(group, out.data());
        EXPECT_EQ((std::string_view{out.data(), end}), text);
    }
}

TEST(detail_ip_format, is_v4_mapped_needs_80_zero_bits_then_16_one_bits) {
    std::array<std::uint8_t, 16> mapped{};
    mapped[10] = 0xFF;
    mapped[11] = 0xFF;
    EXPECT_TRUE(is_v4_mapped(mapped));
    mapped[12] = 192;
    mapped[15] = 1;
    EXPECT_TRUE(is_v4_mapped(mapped));
    for (std::size_t i = 0; i < 12; ++i) {
        for (const unsigned int bit : {0x01U, 0x80U}) {
            std::array<std::uint8_t, 16> other = mapped;
            other[i] = static_cast<std::uint8_t>(other[i] ^ bit);
            EXPECT_FALSE(is_v4_mapped(other)) << i << " " << bit;
        }
    }
}

TEST(detail_ip_format, is_v4_mapped_rejects_other_embeddings) {
    for (const auto& groups : std::vector<std::array<std::uint16_t, 8>>{{0, 0, 0, 0, 0, 0, 0, 0},
             {0, 0, 0, 0, 0, 0, 0x102, 0x304}, {0, 0, 0, 0, 0, 0xFFFE, 0x102, 0x304},
             {0, 0, 0, 0, 1, 0xFFFF, 0x102, 0x304}, {0x64, 0xFF9B, 0, 0, 0, 0, 0x102, 0x304}}) {
        EXPECT_FALSE(is_v4_mapped(from_groups(groups).to_bytes())) << from_groups(groups).to_string();
    }
}

} // namespace
