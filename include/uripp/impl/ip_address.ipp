#pragma once

#include "uripp/ip_address.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace uripp {

inline auto ipv4_address::to_string() const -> std::string {
    std::array<char, detail::max_ipv4_text_length> buffer{};
    const char* const end = detail::write_ipv4(m_bytes, buffer.data());
    return std::string{buffer.data(), static_cast<std::size_t>(end - buffer.data())};
}

constexpr ipv6_address::ipv6_address(const ipv4_address& address) noexcept {
    const std::array<std::uint8_t, 4> octets = address.to_bytes();
    m_bytes[10] = 0xFF;
    m_bytes[11] = 0xFF;
    for (std::size_t i = 0; i < octets.size(); ++i) {
        m_bytes[12 + i] = octets[i];
    }
}

inline auto ipv6_address::to_string() const -> std::string {
    std::array<char, detail::max_ipv6_text_length> buffer{};
    const char* const end = detail::write_ipv6(m_bytes, buffer.data());
    return std::string{buffer.data(), static_cast<std::size_t>(end - buffer.data())};
}

constexpr auto parse_ipv4_address(std::string_view text) noexcept -> result<ipv4_address> {
    const std::optional<std::array<std::uint8_t, 4>> octets = detail::parse_ipv4(text);
    if (!octets) {
        return std::unexpected{error::invalid_ip_literal};
    }
    return ipv4_address{*octets};
}

constexpr auto parse_ipv6_address(std::string_view text) noexcept -> result<ipv6_address> {
    const result<std::array<std::uint8_t, 16>> octets = detail::parse_ipv6(text);
    if (!octets) {
        return std::unexpected{octets.error()};
    }
    return ipv6_address{*octets};
}

} // namespace uripp
