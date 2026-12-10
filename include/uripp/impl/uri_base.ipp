#pragma once

#include "uripp/uri_base.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace uripp {

constexpr auto uri_base::reference_kind(this const auto& self) noexcept -> uripp::reference_kind {
    if (self.has_scheme()) {
        return uripp::reference_kind::uri;
    }
    if (self.has_authority()) {
        return uripp::reference_kind::network_path;
    }
    if (self.path().starts_with('/')) {
        return uripp::reference_kind::absolute_path;
    }
    return uripp::reference_kind::relative_path;
}

constexpr auto uri_base::port_number(this const auto& self) noexcept -> result<std::optional<std::uint16_t>> {
    const std::string_view port = original(self, detail::component::port);
    if (port.empty()) {
        return std::optional<std::uint16_t>{};
    }
    std::size_t pos = 0;
    while (pos < port.size() && port[pos] == '0') {
        ++pos;
    }
    // Beyond 5 significant digits the number exceeds 65535; up to 5 it fits std::uint32_t.
    if (port.size() - pos > 5) {
        return std::unexpected{uripp::error::port_out_of_range};
    }
    std::uint32_t value = 0;
    for (; pos < port.size(); ++pos) {
        value = (value * 10U) + static_cast<std::uint32_t>(port[pos] - '0');
    }
    if (value > 65535U) {
        return std::unexpected{uripp::error::port_out_of_range};
    }
    return std::optional<std::uint16_t>{static_cast<std::uint16_t>(value)};
}

constexpr auto uri_base::effective_port(this const auto& self) noexcept -> result<std::optional<std::uint16_t>> {
    const result<std::optional<std::uint16_t>> number = self.port_number();
    if (!number || number->has_value() || !self.has_scheme()) {
        return number;
    }
    return uripp::default_port(self.scheme());
}

auto uri_base::effective_port(this const auto& self, const scheme_table& table) noexcept
    -> result<std::optional<std::uint16_t>> {
    const result<std::optional<std::uint16_t>> number = self.port_number();
    if (!number || number->has_value() || !self.has_scheme()) {
        return number;
    }
    return table.default_port(self.scheme());
}

constexpr auto uri_base::host_ipv6(this const auto& self) noexcept -> std::optional<ipv6_address> {
    if (self.host_kind() != uripp::host_kind::ipv6) {
        return std::nullopt;
    }
    const result<ipv6_address> address = detail::parse_ipv6(self.host_address());
    if (!address) {
        return std::nullopt;
    }
    return *address;
}

constexpr auto uri_base::host_ipvfuture(this const auto& self) noexcept -> std::optional<ipvfuture> {
    if (self.host_kind() != uripp::host_kind::ipvfuture) {
        return std::nullopt;
    }
    const result<ipvfuture> address = detail::parse_ipvfuture(self.host_address());
    if (!address) {
        return std::nullopt;
    }
    return *address;
}

constexpr auto uri_base::host_address(this const auto& self) noexcept -> std::string_view {
    const std::string_view host = self.host();
    const uripp::host_kind kind = self.host_kind();
    if (kind == uripp::host_kind::ipv6 || kind == uripp::host_kind::ipvfuture) {
        return std::string_view{host.data() + 1, host.size() - 2};
    }
    return host;
}

auto uri_base::decoded_host(this const auto& self) -> result<std::string> {
    const std::string_view host = self.host();
    if (self.host_kind() != uripp::host_kind::name) {
        return std::string{host};
    }
    // The raw bytes of a host name are all allowed, so only the decoded ones need checking.
    for (std::size_t pos = 0; pos < host.size();) {
        const detail::decoded_byte byte = detail::decode_at(host, pos, false);
        if (byte.from_percent && detail::is_forbidden_in_decoded_host(byte.value)) {
            return std::unexpected{uripp::error::delimiter_in_decoded_host};
        }
        pos = byte.next;
    }
    return detail::decode_valid(host, false);
}

auto uri_base::display_text(this const auto& self) -> std::string {
    const std::string_view text = text_of(self);
    if (!self.has_password()) {
        return std::string{text};
    }
    const detail::text_range password = where(self, detail::component::password);
    const std::size_t colon = password.begin - 1;
    std::string out;
    out.reserve(text.size() - (password.end - colon));
    out.append(text.substr(0, colon));
    out.append(text.substr(password.end));
    return out;
}

} // namespace uripp
