#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/component_reading.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/params_view.hpp"
#include "uripp/scheme.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"

#include <concepts>
#include <cstdint>
#include <format>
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
    /// @name Existence
    /// Whether each component exists. An empty component exists: "http://a/?" has an empty query, "http://a/" has no
    /// query. The path always exists.
    ///@{

    [[nodiscard]] constexpr auto has_scheme(this const auto& self) noexcept -> bool {
        return exists(self, detail::component::scheme);
    }

    /// Whether there is a scheme equal to `name` when ASCII letters compare in either case, as "HTTPS" and "https";
    /// other bytes compare as they are. `name` is not checked: one that is no valid scheme is never equal, the empty
    /// one included, so has_scheme("") is false even when has_scheme() is true.
    [[nodiscard]] constexpr auto has_scheme(this const auto& self, std::string_view name) noexcept -> bool {
        return exists(self, detail::component::scheme) &&
            detail::ascii_iequals(original(self, detail::component::scheme), name);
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

    ///@}

    /// @name Original forms
    /// The part of the text, neither copied nor changed, without delimiters; empty when the component is missing.
    ///@{

    /// Its case is that of the text.
    [[nodiscard]] constexpr auto scheme(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::scheme);
    }

    /// It has no decoded form, since decoding it whole would confuse its delimiters.
    [[nodiscard]] constexpr auto authority(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::authority);
    }

    [[nodiscard]] constexpr auto userinfo(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::userinfo);
    }

    /// The userinfo before its first ':', or all of it.
    [[nodiscard]] constexpr auto user(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::user);
    }

    /// The userinfo after its first ':'.
    [[nodiscard]] constexpr auto password(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::password);
    }

    /// An IP literal keeps its brackets, as in "[::1]".
    [[nodiscard]] constexpr auto host(this const auto& self) noexcept -> std::string_view {
        return original(self, detail::component::host);
    }

    /// Digits only, possibly none.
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

    ///@}

    /// @name Decoded forms
    /// Each "%XX" decoded to one byte; '+' and every other byte unchanged. Each is a new string, empty when the
    /// component is missing. They never fail: parsing has checked every '%'. Not to allocate, give the original form
    /// to uripp::decode with a buffer, or compare it with uripp::decoded_equals or uripp::decoded_iequals.
    ///@{

    [[nodiscard]] auto decoded_userinfo(this const auto& self) -> std::string {
        return decoded(self, detail::component::userinfo);
    }

    [[nodiscard]] auto decoded_user(this const auto& self) -> std::string {
        return decoded(self, detail::component::user);
    }

    [[nodiscard]] auto decoded_password(this const auto& self) -> std::string {
        return decoded(self, detail::component::password);
    }

    /// A decoded '/' cannot be told from one that was "%2F"; to tell them apart, decode segment by segment with
    /// segments().decoded().
    [[nodiscard]] auto decoded_path(this const auto& self) -> std::string {
        return decoded(self, detail::component::path);
    }

    /// A decoded '&' cannot be told from one that was "%26"; to tell them apart, decode parameter by parameter with
    /// params().
    [[nodiscard]] auto decoded_query(this const auto& self) -> std::string {
        return decoded(self, detail::component::query);
    }

    [[nodiscard]] auto decoded_fragment(this const auto& self) -> std::string {
        return decoded(self, detail::component::fragment);
    }

    ///@}

    [[nodiscard]] constexpr auto reference_kind(this const auto& self) noexcept -> uripp::reference_kind;

    /// The number of the port: nothing when the port is missing or empty; otherwise its decimal value, leading zeros
    /// allowed, so "0080" is 80. Fails with port_out_of_range above 65535; the arithmetic cannot overflow, however
    /// many digits the port has.
    [[nodiscard]] constexpr auto port_number(this const auto& self) noexcept -> result<std::optional<std::uint16_t>> {
        return detail::port_number_of(original(self, detail::component::port));
    }

    /// The port that the URI uses: the number of its port when it has one; otherwise the default port of its scheme in
    /// the built-in scheme table; otherwise nothing. Fails as port_number() does.
    [[nodiscard]] constexpr auto effective_port(this const auto& self) noexcept -> result<std::optional<std::uint16_t>>;

    /// The port that the URI uses, as effective_port() gives it, with the default ports of `table`.
    [[nodiscard]] auto effective_port(this const auto& self, const scheme_table& table) noexcept
        -> result<std::optional<std::uint16_t>>;

    [[nodiscard]] constexpr auto host_kind(this const auto& self) noexcept -> uripp::host_kind {
        return offsets(self).host_kind();
    }

    /// The IPv4 address of a host of kind ipv4, computed anew from the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipv4(this const auto& self) noexcept -> std::optional<ipv4_address> {
        return detail::host_ipv4_of(self.host(), self.host_kind());
    }

    /// The IPv6 address of a host of kind ipv6, computed anew from the text; otherwise nothing. Its RFC 5952 text is
    /// `to_string()` of the address.
    [[nodiscard]] constexpr auto host_ipv6(this const auto& self) noexcept -> std::optional<ipv6_address> {
        return detail::host_ipv6_of(self.host(), self.host_kind());
    }

    /// The version and the address of a host of kind ipvfuture, both parts of the text; otherwise nothing.
    [[nodiscard]] constexpr auto host_ipvfuture(this const auto& self) noexcept -> std::optional<ipvfuture> {
        return detail::host_ipvfuture_of(self.host(), self.host_kind());
    }

    /// The text of the address of an IP literal, without its brackets: "::1" for "[::1]"; otherwise the host.
    [[nodiscard]] constexpr auto host_address(this const auto& self) noexcept -> std::string_view {
        return detail::host_address_of(self.host(), self.host_kind());
    }

    /// The decoded form of the host. A host name is decoded, and fails with delimiter_in_decoded_host when a "%XX"
    /// decodes to a control byte, a space, DEL, or one of "/\?#@:[]%"; the original form stays readable. An IP
    /// literal holds no '%': it is returned as it is and never fails. Without an authority it is empty.
    [[nodiscard]] auto decoded_host(this const auto& self) -> result<std::string> {
        return detail::decoded_host_of(self.host(), self.host_kind());
    }

    /// A segment's decoded form is in segments().decoded().
    [[nodiscard]] constexpr auto segments(this const auto& self) noexcept -> segments_view {
        return detail::access::construct<segments_view>(self.path());
    }

    /// The parameters of the query, split and decoded by `rules`; none when the query is missing or empty.
    [[nodiscard]] constexpr auto params(this const auto& self, const query_rules& rules = {}) noexcept -> params_view {
        return detail::access::construct<params_view>(self.query(), rules);
    }

    /// @name Combinations
    /// Consecutive parts of the text, neither copied nor changed; data() points to where each starts in the text.
    ///@{

    /// The request target: the path, and the '?' and the query when there is one, up to the '#' of a fragment, as
    /// "/p?q" in "http://u@h:8/p?q#f". With an empty path it is empty or starts with '?', while HTTP then sends "/"
    /// (RFC 9112 section 3.2.1): the caller adds it.
    [[nodiscard]] constexpr auto target(this const auto& self) noexcept -> std::string_view {
        const std::string_view text = text_of(self);
        return detail::slice(text, detail::target_range(offsets(self), text.size()));
    }

    /// The host, and the ':' and the port when there is one: the authority without its userinfo, as "h:8" in
    /// "http://u@h:8/p?q#f". Empty without an authority.
    [[nodiscard]] constexpr auto host_and_port(this const auto& self) noexcept -> std::string_view {
        const std::string_view text = text_of(self);
        return detail::slice(text, detail::host_and_port_range(offsets(self), text.size()));
    }

    /// Everything before the path when there is an authority: the scheme and ':', "//" and the authority, as
    /// "http://u@h:8" in "http://u@h:8/p?q#f"; empty, at the start of the text, without an authority. It includes the
    /// userinfo: it is not the origin of RFC 6454, which compares only the scheme, the host and the port.
    [[nodiscard]] constexpr auto origin(this const auto& self) noexcept -> std::string_view {
        const std::string_view text = text_of(self);
        return detail::slice(text, detail::origin_range(offsets(self), text.size()));
    }

    /// From the path to the end of the text: the path, the query and the fragment with their delimiters, as "/p?q#f"
    /// in "http://u@h:8/p?q#f".
    [[nodiscard]] constexpr auto resource(this const auto& self) noexcept -> std::string_view {
        const std::string_view text = text_of(self);
        return detail::slice(text, detail::resource_range(offsets(self), text.size()));
    }

    ///@}

    /// The text without the password and the ':' before it, for logs and display: "http://u:secret@h/" gives
    /// "http://u@h/". Without a password it is the text.
    [[nodiscard]] auto display_text(this const auto& self) -> std::string;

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

    [[nodiscard]] static auto decoded(const auto& uri, detail::component c) -> std::string {
        return detail::decode_component(original(uri, c));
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

/// Formats the whole text of a URI view or value, not its display text, with the format specification of a string:
/// fill, alignment, width and precision.
// The constraint limits the specialization to types derived from uri_base, which are program-defined, as
// [namespace.std] requires; the check does not look at the constraint of a partial specialization.
// NOLINTBEGIN(bugprone-std-namespace-modification)
template <class Uri>
requires std::derived_from<Uri, uripp::uri_base>
struct std::formatter<Uri, char> : std::formatter<std::string_view, char> {
    template <class FormatContext>
    auto format(const Uri& uri, FormatContext& ctx) const -> typename FormatContext::iterator {
        return std::formatter<std::string_view, char>::format(uri.text(), ctx);
    }
};
// NOLINTEND(bugprone-std-namespace-modification)

#include "uripp/impl/uri_base.ipp"
