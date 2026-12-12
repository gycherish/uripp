#pragma once

#include "uripp/detail/component_reading.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace uripp::detail {

constexpr auto port_number_of(std::string_view port) noexcept -> result<std::optional<std::uint16_t>> {
    if (port.empty()) {
        return std::optional<std::uint16_t>{};
    }
    std::size_t pos = 0;
    while (pos < port.size() && port[pos] == '0') {
        ++pos;
    }
    // Beyond 5 significant digits the number exceeds 65535; up to 5 it fits std::uint32_t.
    if (port.size() - pos > 5) {
        return std::unexpected{error::port_out_of_range};
    }
    std::uint32_t value = 0;
    for (; pos < port.size(); ++pos) {
        value = (value * 10U) + static_cast<std::uint32_t>(port[pos] - '0');
    }
    if (value > 65535U) {
        return std::unexpected{error::port_out_of_range};
    }
    return std::optional<std::uint16_t>{static_cast<std::uint16_t>(value)};
}

constexpr auto host_ipv4_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipv4_address> {
    if (kind != uripp::host_kind::ipv4) {
        return std::nullopt;
    }
    const result<ipv4_address> address = parse_ipv4_address(host);
    if (!address) {
        return std::nullopt;
    }
    return *address;
}

constexpr auto host_ipv6_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipv6_address> {
    if (kind != uripp::host_kind::ipv6) {
        return std::nullopt;
    }
    const result<ipv6_address> address = parse_ipv6_address(host_address_of(host, kind));
    if (!address) {
        return std::nullopt;
    }
    return *address;
}

constexpr auto host_ipvfuture_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipvfuture> {
    if (kind != uripp::host_kind::ipvfuture) {
        return std::nullopt;
    }
    const result<ipvfuture> parts = parse_ipvfuture(host_address_of(host, kind));
    if (!parts) {
        return std::nullopt;
    }
    return *parts;
}

inline auto decoded_host_of(std::string_view host, uripp::host_kind kind) -> result<std::string> {
    if (kind != uripp::host_kind::name) {
        return std::string{host};
    }
    // The raw bytes of a host name are all allowed, so only the decoded ones need checking.
    for (std::size_t pos = 0; pos < host.size();) {
        const decoded_byte byte = decode_at(host, pos, false);
        if (byte.from_percent && is_forbidden_in_decoded_host(byte.value)) {
            return std::unexpected{error::delimiter_in_decoded_host};
        }
        pos = byte.next;
    }
    return decode_valid(host, false);
}

} // namespace uripp::detail
