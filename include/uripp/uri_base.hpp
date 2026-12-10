#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/params_view.hpp"
#include "uripp/scheme.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>

namespace uripp {

class uri;
class uri_view;

/// The read-only access that URI views and URI values share: every accessor of uri_view is defined here.
///
/// It cannot be used on its own: it holds the offset table of the text, and the derived type holds the text. Each
/// accessor takes the derived object as its explicit object parameter and reads the text through the derived type's
/// `text()`, so an accessor called through a `const uri_base&` does not compile: write a parameter as `uri_view`, not
/// as `uri_base`. Only the library derives from it; its constructors and assignments are private, so that a table is
/// never copied or replaced apart from its text. There are no virtual functions, and nothing is cached. Every
/// std::string_view and view that an accessor returns refers to the text of the object, and is valid until the object
/// changes or is destroyed: on a temporary object, until the end of the full expression.
class uri_base {
public:
    // Whether each component exists. An empty component exists: "http://a/?" has an empty query, "http://a/" has no
    // query. The path always exists.

    [[nodiscard]] constexpr auto has_scheme(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::scheme);
    }

    /// Whether there is an authority: the reference has "//", as in "file:///etc/hosts", whose authority is empty.
    [[nodiscard]] constexpr auto has_authority(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::authority);
    }

    /// Whether there is a userinfo: the authority has an '@'.
    [[nodiscard]] constexpr auto has_userinfo(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::userinfo);
    }

    /// Whether there is a user: exactly when there is a userinfo.
    [[nodiscard]] constexpr auto has_user(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::user);
    }

    /// Whether there is a password: the userinfo has a ':'.
    [[nodiscard]] constexpr auto has_password(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::password);
    }

    /// Whether there is a host: exactly when there is an authority. Whether the host is empty is `host().empty()`.
    [[nodiscard]] constexpr auto has_host(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::host);
    }

    /// Whether there is a port: the host is followed by a ':'.
    [[nodiscard]] constexpr auto has_port(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::port);
    }

    [[nodiscard]] constexpr auto has_query(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::query);
    }

    [[nodiscard]] constexpr auto has_fragment(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::fragment);
    }

    // The original forms: the part of the text, neither copied nor changed, without delimiters; empty when the
    // component is missing.

    /// The original form of the scheme, without its ':'; its case is that of the text.
    [[nodiscard]] constexpr auto scheme(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::scheme);
    }

    /// The original form of the authority, without its "//": userinfo, host and port. It has no decoded form, since
    /// decoding it whole would confuse its delimiters.
    [[nodiscard]] constexpr auto authority(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::authority);
    }

    [[nodiscard]] constexpr auto userinfo(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::userinfo);
    }

    /// The original form of the user: the userinfo before its first ':', or all of it.
    [[nodiscard]] constexpr auto user(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::user);
    }

    /// The original form of the password: the userinfo after its first ':'.
    [[nodiscard]] constexpr auto password(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::password);
    }

    /// The original form of the host; an IP literal keeps its brackets, as in "[::1]".
    [[nodiscard]] constexpr auto host(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::host);
    }

    /// The original form of the port, digits only, without its ':'.
    [[nodiscard]] constexpr auto port(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::port);
    }

    [[nodiscard]] constexpr auto path(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::path);
    }

    [[nodiscard]] constexpr auto query(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::query);
    }

    [[nodiscard]] constexpr auto fragment(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::fragment);
    }

    // The decoded forms: each "%XX" decoded to one byte; '+' and every other byte unchanged. Each is a new string,
    // empty when the component is missing. They never fail: parsing has checked every '%'.

    [[nodiscard]] auto decoded_userinfo(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::userinfo), false);
    }

    [[nodiscard]] auto decoded_user(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::user), false);
    }

    [[nodiscard]] auto decoded_password(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::password), false);
    }

    /// The decoded form of the path. A decoded '/' cannot be told from one that was "%2F"; to tell them apart, decode
    /// segment by segment with segments().decoded().
    [[nodiscard]] auto decoded_path(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::path), false);
    }

    /// The decoded form of the query. A decoded '&' cannot be told from one that was "%26"; to tell them apart,
    /// decode parameter by parameter with params().
    [[nodiscard]] auto decoded_query(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::query), false);
    }

    [[nodiscard]] auto decoded_fragment(this const auto& self) -> std::string {
        return detail::decode_valid(original(self, detail::component::fragment), false);
    }

    [[nodiscard]] constexpr auto reference_kind(this const auto& self) noexcept -> uripp::reference_kind {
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

    /// The number of the port: nothing when the port is missing or empty; otherwise its decimal value, leading zeros
    /// allowed, so "0080" is 80. Fails with port_out_of_range above 65535; the arithmetic cannot overflow, however
    /// many digits the port has.
    [[nodiscard]] constexpr auto port_number(this const auto& self) noexcept -> result<std::optional<std::uint16_t>> {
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

    /// The port that the URI uses: the number of its port when it has one; otherwise the default port of its scheme in
    /// the built-in scheme table; otherwise nothing. Fails as port_number() does.
    [[nodiscard]] constexpr auto effective_port(this const auto& self) noexcept
        -> result<std::optional<std::uint16_t>> {
        const result<std::optional<std::uint16_t>> number = self.port_number();
        if (!number || number->has_value() || !self.has_scheme()) {
            return number;
        }
        return uripp::default_port(self.scheme());
    }

    /// The port that the URI uses, as effective_port() gives it, with the default ports of `table`.
    [[nodiscard]] auto effective_port(this const auto& self, const scheme_table& table) noexcept
        -> result<std::optional<std::uint16_t>> {
        const result<std::optional<std::uint16_t>> number = self.port_number();
        if (!number || number->has_value() || !self.has_scheme()) {
            return number;
        }
        return table.default_port(self.scheme());
    }

    /// The kind of the host, decided when the text was parsed, whatever the scheme; host_kind::none when there is no
    /// authority.
    [[nodiscard]] constexpr auto host_kind(this const auto& self) noexcept -> uripp::host_kind {
        return offsets(self).host_kind();
    }

    /// The IPv4 address of a host of kind ipv4, computed anew from the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipv4(this const auto& self) noexcept -> std::optional<ipv4_address> {
        if (self.host_kind() != uripp::host_kind::ipv4) {
            return std::nullopt;
        }
        return detail::parse_ipv4(self.host());
    }

    /// The IPv6 address of a host of kind ipv6, computed anew from the text; otherwise nothing. Its RFC 5952 text is
    /// `to_string()` of the address.
    [[nodiscard]] constexpr auto host_ipv6(this const auto& self) noexcept -> std::optional<ipv6_address> {
        if (self.host_kind() != uripp::host_kind::ipv6) {
            return std::nullopt;
        }
        const result<ipv6_address> address = detail::parse_ipv6(self.host_address());
        if (!address) {
            return std::nullopt;
        }
        return *address;
    }

    /// The version and the address of a host of kind ipvfuture, both parts of the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipvfuture(this const auto& self) noexcept -> std::optional<ipvfuture> {
        if (self.host_kind() != uripp::host_kind::ipvfuture) {
            return std::nullopt;
        }
        const result<ipvfuture> address = detail::parse_ipvfuture(self.host_address());
        if (!address) {
            return std::nullopt;
        }
        return *address;
    }

    /// The text of the address of an IP literal, without its brackets: "::1" for "[::1]"; otherwise the host.
    [[nodiscard]] constexpr auto host_address(this const auto& self) noexcept -> std::string_view {
        const std::string_view host = self.host();
        const uripp::host_kind kind = self.host_kind();
        if (kind == uripp::host_kind::ipv6 || kind == uripp::host_kind::ipvfuture) {
            return std::string_view{host.data() + 1, host.size() - 2};
        }
        return host;
    }

    /// The decoded form of the host. A host name is decoded, and fails with delimiter_in_decoded_host when a "%XX"
    /// decodes to a control byte, a space, DEL, or one of "/\?#@:[]%"; the original form stays readable. An IP
    /// literal holds no '%': it is returned as it is and never fails. Without an authority it is empty.
    [[nodiscard]] auto decoded_host(this const auto& self) -> result<std::string> {
        const std::string_view host = self.host();
        if (self.host_kind() != uripp::host_kind::name) {
            return std::string{host};
        }
        // The raw bytes of a host name are all allowed, so only the decoded ones need checking.
        for (std::size_t pos = 0; pos < host.size();) {
            const detail::decoded_byte decoded = detail::decode_at(host, pos, false);
            if (decoded.from_percent && detail::is_forbidden_in_decoded_host(decoded.value)) {
                return std::unexpected{uripp::error::delimiter_in_decoded_host};
            }
            pos = decoded.next;
        }
        return detail::decode_valid(host, false);
    }

    /// The segments of the path. A segment's decoded form is in segments().decoded().
    [[nodiscard]] constexpr auto segments(this const auto& self) noexcept -> segments_view {
        return detail::access::construct<segments_view>(self.path());
    }

    /// The parameters of the query, split and decoded by `rules`; none when the query is missing or empty.
    [[nodiscard]] constexpr auto params(this const auto& self, const query_rules& rules = {}) noexcept -> params_view {
        return detail::access::construct<params_view>(self.query(), rules);
    }

    /// The text without the password and the ':' before it, for logs and display: "http://u:secret@h/" gives
    /// "http://u@h/". Without a password it is the text.
    [[nodiscard]] auto display_text(this const auto& self) -> std::string {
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

private:
    friend class uri;
    friend class uri_view;
    friend struct detail::access;

    constexpr uri_base() noexcept = default;

    /// `offsets` must be the table that detail::parse_offsets gives for the text of the derived object.
    constexpr explicit uri_base(const detail::offset_table& offsets) noexcept : m_offsets{offsets} {}

    // Copied and assigned only as part of a derived object, together with its text.
    constexpr uri_base(const uri_base&) noexcept = default;
    constexpr uri_base(uri_base&&) noexcept = default;
    constexpr auto operator=(const uri_base&) noexcept -> uri_base& = default;
    constexpr auto operator=(uri_base&&) noexcept -> uri_base& = default;

    /// Replaces the whole offset table, in the same change that replaces the text. The new table must be the one that
    /// detail::parse_offsets gives for the new text; no single value of it is ever changed.
    constexpr auto replace_offsets(const detail::offset_table& offsets) noexcept -> void { m_offsets = offsets; }

    /// The text of `uri`, the object an accessor was called on. Only a derived type has a text, so every accessor
    /// that reads the text gets it here, and the assertion explains the failure of a call through a uri_base.
    template <class Uri> [[nodiscard]] static constexpr auto text_of(const Uri& uri) noexcept -> std::string_view {
        static_assert(
            !std::is_same_v<Uri, uri_base>, "call this through uri_view or uri; uri_base cannot be used on its own");
        if constexpr (std::is_same_v<Uri, uri_base>) {
            return {};
        } else {
            return uri.text();
        }
    }

    [[nodiscard]] static constexpr auto offsets(const uri_base& uri) noexcept -> const detail::offset_table& {
        return uri.m_offsets;
    }

    [[nodiscard]] static constexpr auto exists(const auto& uri, detail::component c) noexcept -> bool {
        return offsets(uri).has(c, text_of(uri).size());
    }

    [[nodiscard]] static constexpr auto where(const auto& uri, detail::component c) noexcept -> detail::text_range {
        return offsets(uri).range(c, text_of(uri).size());
    }

    [[nodiscard]] static constexpr auto original(const auto& uri, detail::component c) noexcept -> std::string_view {
        return offsets(uri).slice(c, text_of(uri));
    }

    detail::offset_table m_offsets{};
};

/// Writes the whole text of a URI view or value, not its display text. It is in the namespace of uri_base, so that
/// argument-dependent lookup finds it for every type derived from uri_base, wherever that type is declared.
template <class Uri>
requires std::derived_from<Uri, uri_base>
auto operator<<(std::ostream& os, const Uri& uri) -> std::ostream& {
    return os << uri.text();
}

} // namespace uripp
