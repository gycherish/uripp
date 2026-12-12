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
