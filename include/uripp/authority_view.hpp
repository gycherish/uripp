#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/component_reading.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace uripp {

/// An authority (RFC 3986 section 3.2), `[ userinfo "@" ] host [ ":" port ]`, parsed from text of the caller's, which
/// it refers to without copying: the text must outlive the view. It serves an HTTP Host field and the request target
/// of CONNECT. The whole text is the authority, read with text(); the host always exists, possibly empty.
///
/// It accepts a userinfo, which RFC 3986 allows and HTTP forbids (RFC 9110 section 4.2.4): reject it with
/// has_userinfo(). Whether a port must be there and lie in 1 to 65535 is the caller's to check by the rules of
/// HTTP. It is no URI view: it has no comparison, hash, stream operator or formatter; use text() for those. Every
/// std::string_view and ipvfuture that an accessor returns refers to the caller's text, not to this view. A view
/// other than the default one comes from parse_authority.
class authority_view {
public:
    /// The view of the empty text: an empty host name, no userinfo and no port, as parse_authority("") gives.
    constexpr authority_view() noexcept = default;

    /// The whole text, the input of the parse byte for byte: the original form of the authority.
    [[nodiscard]] constexpr auto text() const noexcept -> std::string_view { return m_text; }

    /// @name Existence
    /// An empty component exists: "@h" has an empty userinfo, "h:" an empty port.
    ///@{

    /// Whether there is an '@'.
    [[nodiscard]] constexpr auto has_userinfo() const noexcept -> bool { return exists(detail::component::userinfo); }

    /// Whether there is a user: exactly when there is a userinfo.
    [[nodiscard]] constexpr auto has_user() const noexcept -> bool { return exists(detail::component::user); }

    /// Whether the userinfo has a ':'.
    [[nodiscard]] constexpr auto has_password() const noexcept -> bool { return exists(detail::component::password); }

    /// Whether the host is followed by a ':'.
    [[nodiscard]] constexpr auto has_port() const noexcept -> bool { return exists(detail::component::port); }

    ///@}

    /// @name Original forms
    /// The part of the text, neither copied nor changed, without delimiters; empty when the component is missing.
    ///@{

    [[nodiscard]] constexpr auto userinfo() const noexcept -> std::string_view {
        return original(detail::component::userinfo);
    }

    /// The userinfo before its first ':', or all of it.
    [[nodiscard]] constexpr auto user() const noexcept -> std::string_view { return original(detail::component::user); }

    /// The userinfo after its first ':'.
    [[nodiscard]] constexpr auto password() const noexcept -> std::string_view {
        return original(detail::component::password);
    }

    /// An IP literal keeps its brackets, as in "[::1]".
    [[nodiscard]] constexpr auto host() const noexcept -> std::string_view { return original(detail::component::host); }

    /// Digits only, possibly none.
    [[nodiscard]] constexpr auto port() const noexcept -> std::string_view { return original(detail::component::port); }

    ///@}

    /// @name Decoded forms
    /// Each "%XX" decoded to one byte; '+' and every other byte unchanged. Each is a new string, empty when the
    /// component is missing. They never fail: parsing has checked every '%'. Not to allocate, give the original form
    /// to uripp::decode with a buffer, or compare it with uripp::decoded_equals or uripp::decoded_iequals.
    ///@{

    [[nodiscard]] auto decoded_userinfo() const -> std::string { return detail::decode_component(userinfo()); }

    [[nodiscard]] auto decoded_user() const -> std::string { return detail::decode_component(user()); }

    [[nodiscard]] auto decoded_password() const -> std::string { return detail::decode_component(password()); }

    ///@}

    /// The number of the port: nothing when the port is missing or empty; otherwise its decimal value, leading zeros
    /// allowed, so "0080" is 80. Fails with port_out_of_range above 65535; the arithmetic cannot overflow, however
    /// many digits the port has.
    [[nodiscard]] constexpr auto port_number() const noexcept -> result<std::optional<std::uint16_t>> {
        return detail::port_number_of(port());
    }

    /// Never host_kind::none: an authority always has a host.
    [[nodiscard]] constexpr auto host_kind() const noexcept -> uripp::host_kind { return m_table.host_kind(); }

    /// The IPv4 address of a host of kind ipv4, computed anew from the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipv4() const noexcept -> std::optional<ipv4_address> {
        return detail::host_ipv4_of(host(), host_kind());
    }

    /// The IPv6 address of a host of kind ipv6, computed anew from the text; otherwise nothing. Its RFC 5952 text is
    /// `to_string()` of the address.
    [[nodiscard]] constexpr auto host_ipv6() const noexcept -> std::optional<ipv6_address> {
        return detail::host_ipv6_of(host(), host_kind());
    }

    /// The version and the address of a host of kind ipvfuture, both parts of the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipvfuture() const noexcept -> std::optional<ipvfuture> {
        return detail::host_ipvfuture_of(host(), host_kind());
    }

    /// The text of the address of an IP literal, without its brackets: "::1" for "[::1]"; otherwise the host.
    [[nodiscard]] constexpr auto host_address() const noexcept -> std::string_view {
        return detail::host_address_of(host(), host_kind());
    }

    /// The decoded form of the host. A host name is decoded, and fails with delimiter_in_decoded_host when a "%XX"
    /// decodes to a control byte, a space, DEL, or one of "/\?#@:[]%"; the original form stays readable. An IP
    /// literal holds no '%': it is returned as it is and never fails.
    [[nodiscard]] auto decoded_host() const -> result<std::string> {
        return detail::decoded_host_of(host(), host_kind());
    }

    /// The host, and the ':' and the port when there is one: the text from the start of the host to its end, without
    /// the userinfo. "h:80" for "u:p@h:80".
    [[nodiscard]] constexpr auto host_and_port() const noexcept -> std::string_view {
        return detail::slice(m_text, detail::host_and_port_range(m_table, m_text.size()));
    }

private:
    friend struct detail::access;

    /// The view of `text`, whose table, made by detail::parse_authority_table, is `table`. It checks nothing.
    constexpr authority_view(std::string_view text, const detail::authority_table& table) noexcept
        : m_text{text}, m_table{table} {}

    [[nodiscard]] constexpr auto exists(detail::component c) const noexcept -> bool {
        return m_table.has(c, m_text.size());
    }

    [[nodiscard]] constexpr auto original(detail::component c) const noexcept -> std::string_view {
        return m_table.slice(c, m_text);
    }

    std::string_view m_text{};
    detail::authority_table m_table{};
};

} // namespace uripp
