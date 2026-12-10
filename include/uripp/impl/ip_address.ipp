#pragma once

#include "uripp/ip_address.hpp"

#include <array>
#include <cstddef>
#include <string>

namespace uripp {

inline auto ipv4_address::to_string() const -> std::string {
    std::array<char, detail::max_ipv4_text_length> buffer{};
    const char* const end = detail::write_ipv4(m_bytes, buffer.data());
    return std::string{buffer.data(), static_cast<std::size_t>(end - buffer.data())};
}

inline auto ipv6_address::to_string() const -> std::string {
    std::array<char, detail::max_ipv6_text_length> buffer{};
    const char* const end = detail::write_ipv6(m_bytes, buffer.data());
    return std::string{buffer.data(), static_cast<std::size_t>(end - buffer.data())};
}

} // namespace uripp
