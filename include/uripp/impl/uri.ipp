#pragma once

#include "uripp/uri.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

namespace uripp {

inline auto uri::parse(std::string_view text, grammar g, parse_options options) -> result<uri> {
    const result<uri_view> view = uripp::parse(text, g, options);
    if (!view) {
        return std::unexpected{view.error()};
    }
    return uri{*view};
}

inline auto uri::from_origin_form(origin_form_view view) -> result<uri> {
    detail::uri_parts parts{.path = {detail::piece{view.path()}}};
    if (view.has_query()) {
        parts.query = detail::piece{view.query()};
    }
    result<detail::assembled> assembled = detail::assemble(parts);
    if (!assembled) {
        return std::unexpected{assembled.error()};
    }
    return uri{std::move(assembled->text), assembled->offsets};
}

inline auto uri::operator=(const uri& other) -> uri& {
    m_text = other.m_text;
    replace_offsets(offsets(other));
    return *this;
}

inline auto uri::reserve(std::size_t n) -> result<void> {
    if (n > max_length) {
        return std::unexpected{error::result_too_long};
    }
    if (n > m_text.capacity()) {
        m_text.reserve(n);
    }
    return {};
}

inline auto uri::swap(uri& other) noexcept -> void {
    const detail::offset_table mine = offsets(*this);
    replace_offsets(offsets(other));
    other.replace_offsets(mine);
    m_text.swap(other.m_text);
}

inline auto uri::set_authority(std::string_view authority) -> result<void> {
    const result<detail::authority_split> split = detail::split_authority(authority);
    if (!split) {
        return std::unexpected{split.error()};
    }
    const auto part = [authority](const detail::text_range& range) -> detail::piece {
        return detail::piece{detail::slice(authority, range)};
    };
    return edit([&](detail::uri_parts& parts) -> void {
        set_host_part(parts, {part(split->host)});
        parts.user = split->user.transform(part);
        parts.password = split->password.transform(part);
        parts.port = split->port.transform(part);
    });
}

inline auto uri::set_decoded_host(std::string_view host) -> result<void> {
    for (const char c : host) {
        if (detail::is_forbidden_in_decoded_host(c)) {
            return std::unexpected{error::delimiter_in_decoded_host};
        }
    }
    return edit([host](detail::uri_parts& parts) -> void {
        set_host_part(parts, {detail::piece::encoded(host, host_name_chars, false)});
    });
}

inline auto uri::set_host_address(std::string_view address) -> result<void> {
    const uripp::host_kind kind = detail::host_address_kind(address);
    if (kind == uripp::host_kind::ipv6) {
        return set_host_in_brackets(address);
    }
    if (kind != uripp::host_kind::ipv4) {
        // A host name only: a '[' would make an IP literal of text that is none.
        if (const result<void> valid = validate(address, host_name_chars); !valid) {
            return valid;
        }
    }
    return edit([address](detail::uri_parts& parts) -> void { set_host_part(parts, {detail::piece{address}}); });
}

inline auto uri::set_decoded_host_address(std::string_view address) -> result<void> {
    const uripp::host_kind kind = detail::host_address_kind(address);
    if (kind == uripp::host_kind::ipv6) {
        return set_host_in_brackets(address);
    }
    if (kind == uripp::host_kind::ipv4) {
        return edit([address](detail::uri_parts& parts) -> void { set_host_part(parts, {detail::piece{address}}); });
    }
    return set_decoded_host(address);
}

inline auto uri::set_host_ipvfuture(std::string_view address) -> result<void> {
    if (const result<ipvfuture> parsed = detail::parse_ipvfuture(address); !parsed) {
        return std::unexpected{parsed.error()};
    }
    return set_host_in_brackets(address);
}

inline auto uri::set_host_ipv4(const ipv4_address& address) -> result<void> {
    std::array<char, detail::max_ipv4_text_length> text{};
    const char* const end = detail::write_ipv4(address.to_bytes(), text.data());
    const std::string_view host{text.data(), end};
    return edit([host](detail::uri_parts& parts) -> void { set_host_part(parts, {detail::piece{host}}); });
}

inline auto uri::set_host_ipv6(const ipv6_address& address) -> result<void> {
    std::array<char, detail::max_ipv6_text_length + 2> text{};
    text[0] = '[';
    char* end = detail::write_ipv6(address.to_bytes(), text.data() + 1);
    *end++ = ']';
    const std::string_view host{text.data(), end};
    return edit([host](detail::uri_parts& parts) -> void { set_host_part(parts, {detail::piece{host}}); });
}

inline auto uri::set_port_number(std::uint16_t number) -> result<void> {
    std::array<char, 5> digits{};
    const std::to_chars_result written = std::to_chars(digits.data(), digits.data() + digits.size(), number);
    const std::string_view port{digits.data(), written.ptr};
    return edit([port](detail::uri_parts& parts) -> void { set_port_part(parts, detail::piece{port}); });
}

inline auto uri::set_path_absolute(bool absolute) -> result<bool> {
    const std::string_view path = this->path();
    if (path.starts_with('/') == absolute) {
        return true;
    }
    if (!absolute && has_authority() && path.size() > 1) {
        return false;
    }
    const detail::piece_list absolute_path{detail::piece{"/"}, detail::piece{path}};
    const result<void> changed = edit([&absolute_path, path, absolute](detail::uri_parts& parts) -> void {
        parts.path = absolute ? detail::piece_seq{absolute_path} : detail::piece_seq{detail::piece{path.substr(1)}};
    });
    if (!changed) {
        return std::unexpected{changed.error()};
    }
    return true;
}

inline auto uri::rewrite(const detail::uri_parts& parts) -> result<void> {
    const result<detail::offset_table> new_offsets = detail::rewrite(m_text, parts);
    if (!new_offsets) {
        after_failure();
        return std::unexpected{new_offsets.error()};
    }
    replace_offsets(*new_offsets);
    return {};
}

template <class Edit> auto uri::edit(const Edit& change) -> result<void> {
    detail::uri_parts parts = detail::parts_of(*this);
    change(parts);
    return rewrite(parts);
}

template <class Edit>
auto uri::set_validated(detail::component c, std::string_view value, const Edit& change) -> result<void> {
    const result<void> valid = detail::validate_component(c, value);
    if (!valid) {
        return valid;
    }
    return edit(change);
}

template <class MakePiece>
auto uri::set_userinfo_part(detail::uri_parts& parts, std::string_view userinfo, const MakePiece& make) noexcept
    -> void {
    const std::size_t colon = detail::find_char(userinfo, ':');
    set_user_part(parts, make(userinfo.substr(0, colon)));
    parts.password =
        colon == std::string_view::npos ? std::nullopt : std::optional<detail::piece>{make(userinfo.substr(colon + 1))};
}

inline auto uri::rewrite_params(std::string_view key, const detail::piece_list* value, const query_rules& rules)
    -> result<std::size_t> {
    const result<detail::params_rewritten> rewritten =
        detail::rewrite_params(m_text, offsets(*this), rules, key, value);
    if (!rewritten) {
        after_failure();
        return std::unexpected{rewritten.error()};
    }
    replace_offsets(rewritten->offsets);
    return rewritten->erased;
}

} // namespace uripp
