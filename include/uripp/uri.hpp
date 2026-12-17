#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/authority.hpp"
#include "uripp/detail/ip_format.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/rewrite_params.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace uripp {

/// A URI reference that owns its text, to build and to modify. Its text always parses back into its components: an
/// original form given to a set_ function is validated, and invalid text fails without escaping; a decoded form is
/// percent-encoded; the components left alone keep their text. When the components alone would not parse back, the
/// path gets a prefix in front: "/" after an authority, "/." for a path that starts with "//" without one, and "./"
/// for a first segment with ':' without a scheme; path() includes it. A change that fails, with result_too_long
/// when the text would be longer than max_length, leaves the value unchanged. A change rewrites the text in place
/// when it fits the capacity and its input does not refer to the text of the value, and otherwise allocates once,
/// growing the capacity by at least half; removals never allocate. Every change invalidates the string_views, views and
/// iterators taken from the value before it, and so do reserve() when it allocates, clear() and swap().
class uri : public uri_base {
public:
    /// The empty relative reference, with the capacity of an empty std::string.
    uri() noexcept = default;

    /// Parses `text` against `g`, as uripp::parse does, and copies it: one allocation.
    [[nodiscard]] static auto parse(
        std::string_view text, grammar g = grammar::uri_reference, parse_options options = {}) -> result<uri>;

    /// The value of the path and the query of `view`, and nothing else; `view` need not outlive the call. A path that
    /// starts with "//" gets "/." in front, so that it is not read as an authority: "//evil.com/x?q" gives
    /// "/.//evil.com/x?q". Fails with result_too_long when that makes the text longer than max_length. One allocation,
    /// for a capacity about the length.
    [[nodiscard]] static auto from_origin_form(origin_form_view view) -> result<uri>;

    /// A copy of the text of `view`, whose components it takes without parsing again: one allocation.
    explicit uri(uri_view view) : uri_base{detail::access::offsets_of(view)}, m_text{view.text()} {}

    uri(const uri& other) = default;

    /// Leaves `other` the empty reference.
    uri(uri&& other) noexcept : uri_base{offsets(other)}, m_text{std::move(other.m_text)} { other.reset(); }

    /// Reuses the capacity of this value when it is enough. On failure this value is unchanged.
    auto operator=(const uri& other) -> uri&;

    /// Leaves `other` the empty reference.
    auto operator=(uri&& other) noexcept -> uri& {
        if (this != &other) {
            m_text = std::move(other.m_text);
            replace_offsets(offsets(other));
            other.reset();
        }
        return *this;
    }

    ~uri() = default;

    [[nodiscard]] auto text() const noexcept -> std::string_view { return m_text; }

    /// The text followed by a NUL; the text itself holds no NUL.
    [[nodiscard]] auto c_str() const noexcept -> const char* { return m_text.c_str(); }

    [[nodiscard]] auto view() const noexcept -> uri_view {
        return detail::access::construct<uri_view>(text(), offsets(*this));
    }

    /// @name Capacity
    ///@{

    /// The longest text the value holds without allocating, not counting the NUL after it; at least the capacity of
    /// a short std::string.
    [[nodiscard]] auto capacity() const noexcept -> std::size_t { return m_text.capacity(); }

    /// Makes capacity() at least `n`, allocating once when it is less; the text stays as it is. Fails with
    /// result_too_long, without allocating, when `n` is above max_length.
    [[nodiscard]] auto reserve(std::size_t n) -> result<void>;

    /// Makes the value the empty reference, keeping its capacity.
    auto clear() noexcept -> void { reset(); }

    /// Exchanges the texts and the components of two values, without allocating. The string_views, views and
    /// iterators of both are invalid afterwards, since a short text lives inside its value; a proxy still refers to
    /// the value it was taken from, and reads what that value now holds.
    auto swap(uri& other) noexcept -> void;

    friend auto swap(uri& a, uri& b) noexcept -> void { a.swap(b); }

    ///@}

    /// Whether the texts are equal byte for byte.
    friend auto operator==(const uri& a, const uri& b) noexcept -> bool { return a.view() == b.view(); }
    friend auto operator==(const uri& a, const uri_view& b) noexcept -> bool { return a.view() == b; }

    /// The order of the texts, byte by byte as unsigned values.
    friend auto operator<=>(const uri& a, const uri& b) noexcept -> std::strong_ordering {
        return a.view() <=> b.view();
    }
    friend auto operator<=>(const uri& a, const uri_view& b) noexcept -> std::strong_ordering { return a.view() <=> b; }

    // On a const value, segments() and params() give the views of uri_base.
    using uri_base::params;
    using uri_base::segments;

    [[nodiscard]] auto segments() noexcept -> segments_ref { return detail::access::construct<segments_ref>(*this); }

    /// Split, compared and encoded by `rules`.
    [[nodiscard]] auto params(const query_rules& rules = {}) noexcept -> params_ref {
        return detail::access::construct<params_ref>(*this, rules);
    }

    /// Its case is kept. An empty scheme is missing_scheme.
    [[nodiscard]] auto set_scheme(std::string_view scheme) -> result<void> {
        return set_validated(detail::component::scheme, scheme,
            [scheme](detail::uri_parts& parts) -> void { parts.scheme = detail::piece{scheme}; });
    }

    auto remove_scheme() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.scheme.reset(); });
    }

    /// Removes the scheme and the authority, keeping the path, the query and the fragment: "http://h/a?q" becomes
    /// "/a?q", and "http://h//a" becomes "/.//a".
    auto remove_origin() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void {
            parts.scheme.reset();
            remove_authority_part(parts);
        });
    }

    /// @name Authority
    /// Setting a component of the authority creates an authority when there is none, with an empty host.
    ///@{

    /// The userinfo and the port that `authority` lacks are removed.
    [[nodiscard]] auto set_authority(std::string_view authority) -> result<void>;

    auto remove_authority() noexcept -> void { remove(remove_authority_part); }

    /// The user is the part before the first ':', and the password the part after it, if there is one.
    [[nodiscard]] auto set_userinfo(std::string_view userinfo) -> result<void> {
        return set_validated(detail::component::userinfo, userinfo, [userinfo](detail::uri_parts& parts) -> void {
            set_userinfo_part(
                parts, userinfo, [](std::string_view part) -> detail::piece { return detail::piece{part}; });
        });
    }

    /// As set_userinfo, with the bytes encoded by userinfo_chars: ':' is not encoded, and still separates.
    [[nodiscard]] auto set_decoded_userinfo(std::string_view userinfo) -> result<void> {
        return edit([userinfo](detail::uri_parts& parts) -> void {
            set_userinfo_part(parts, userinfo, [](std::string_view part) -> detail::piece {
                return detail::piece::encoded(part, userinfo_chars, false);
            });
        });
    }

    /// Removes the userinfo with its '@'.
    auto remove_userinfo() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void {
            parts.user.reset();
            parts.password.reset();
        });
    }

    /// The user has no ':'; the password stays.
    [[nodiscard]] auto set_user(std::string_view user) -> result<void> {
        return set_validated(detail::component::user, user,
            [user](detail::uri_parts& parts) -> void { set_user_part(parts, detail::piece{user}); });
    }

    /// As set_user, with the bytes encoded by user_chars: ':' is encoded.
    [[nodiscard]] auto set_decoded_user(std::string_view user) -> result<void> {
        return edit([user](detail::uri_parts& parts) -> void {
            set_user_part(parts, detail::piece::encoded(user, user_chars, false));
        });
    }

    /// Without a userinfo, the user is empty.
    [[nodiscard]] auto set_password(std::string_view password) -> result<void> {
        return set_validated(detail::component::password, password,
            [password](detail::uri_parts& parts) -> void { set_password_part(parts, detail::piece{password}); });
    }

    [[nodiscard]] auto set_decoded_password(std::string_view password) -> result<void> {
        return edit([password](detail::uri_parts& parts) -> void {
            set_password_part(parts, detail::piece::encoded(password, password_chars, false));
        });
    }

    /// Removes the password with the ':' before it; the user stays.
    auto remove_password() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.password.reset(); });
    }

    /// A host name, or an IP literal in brackets. Its kind is that of the text, as parsing decides it.
    [[nodiscard]] auto set_host(std::string_view host) -> result<void> {
        return set_validated(detail::component::host, host,
            [host](detail::uri_parts& parts) -> void { set_host_part(parts, {detail::piece{host}}); });
    }

    /// Sets the host to the host name `host`, encoded by host_name_chars. A byte that decoded_host() refuses, a
    /// control byte, a space, DEL or one of "/\?#@:[]%", is delimiter_in_decoded_host. An IP address is set with
    /// set_decoded_host_address, set_host_ipv4, set_host_ipv6 or set_host.
    [[nodiscard]] auto set_decoded_host(std::string_view host) -> result<void>;

    /// Sets the host from address text without brackets: IPv6 text gets brackets and stays as it is written, so
    /// "2001:DB8::1" gives "[2001:DB8::1]"; IPv4 text is the host as it is; any other text is a host name, which
    /// must be unreserved and sub-delims characters and valid "%XX", so "[::1]" is invalid_character. IPvFuture is
    /// not recognized: "va.gov" and "v1.x" are host names; set_host_ipvfuture sets one.
    [[nodiscard]] auto set_host_address(std::string_view address) -> result<void>;

    /// As set_host_address, with a host name encoded as set_decoded_host encodes it.
    [[nodiscard]] auto set_decoded_host_address(std::string_view address) -> result<void>;

    /// Sets the host to the IPvFuture `address`, without brackets, such as "v1.x"; the 'v' may be either case. Text
    /// that is no IPvFuture is invalid_ip_literal.
    [[nodiscard]] auto set_host_ipvfuture(std::string_view address) -> result<void>;

    /// Sets the host to the dotted decimal of `address`.
    [[nodiscard]] auto set_host_ipv4(const ipv4_address& address) -> result<void>;

    /// Sets the host to the RFC 5952 text of `address` in brackets.
    [[nodiscard]] auto set_host_ipv6(const ipv6_address& address) -> result<void>;

    /// Digits, possibly none, as many as given.
    [[nodiscard]] auto set_port(std::string_view port) -> result<void> {
        return set_validated(detail::component::port, port,
            [port](detail::uri_parts& parts) -> void { set_port_part(parts, detail::piece{port}); });
    }

    /// Sets the port to the decimal digits of `number`, without leading zeros.
    [[nodiscard]] auto set_port_number(std::uint16_t number) -> result<void>;

    /// Removes the port with the ':' before it.
    auto remove_port() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.port.reset(); });
    }

    ///@}

    /// The path gets a prefix in front when it needs one.
    [[nodiscard]] auto set_path(std::string_view path) -> result<void> {
        return set_validated(detail::component::path, path,
            [path](detail::uri_parts& parts) -> void { parts.path = {detail::piece{path}}; });
    }

    /// As set_path, with the bytes encoded by path_chars: '/' is not encoded, and still separates segments.
    [[nodiscard]] auto set_decoded_path(std::string_view path) -> result<void> {
        return edit([path](detail::uri_parts& parts) -> void {
            parts.path = {detail::piece::encoded(path, path_chars, false)};
        });
    }

    /// Makes the path start with '/', or not. Gives false, and changes nothing, when it cannot: a path after an
    /// authority is empty or starts with '/', so only "/" can lose it there. A path that loses its '/' gets a prefix
    /// when it needs one: "/a:b" without a scheme becomes "./a:b".
    [[nodiscard]] auto set_path_absolute(bool absolute) -> result<bool>;

    /// An empty query leaves "?".
    [[nodiscard]] auto set_query(std::string_view query) -> result<void> {
        return set_validated(detail::component::query, query,
            [query](detail::uri_parts& parts) -> void { parts.query = detail::piece{query}; });
    }

    /// As set_query, with the bytes encoded by query_chars: '&' and '=' are not encoded. A parameter is set with
    /// params().
    [[nodiscard]] auto set_decoded_query(std::string_view query) -> result<void> {
        return edit([query](detail::uri_parts& parts) -> void {
            parts.query = detail::piece::encoded(query, query_chars, false);
        });
    }

    /// Removes the query with its '?'.
    auto remove_query() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.query.reset(); });
    }

    /// An empty fragment leaves "#".
    [[nodiscard]] auto set_fragment(std::string_view fragment) -> result<void> {
        return set_validated(detail::component::fragment, fragment,
            [fragment](detail::uri_parts& parts) -> void { parts.fragment = detail::piece{fragment}; });
    }

    [[nodiscard]] auto set_decoded_fragment(std::string_view fragment) -> result<void> {
        return edit([fragment](detail::uri_parts& parts) -> void {
            parts.fragment = detail::piece::encoded(fragment, fragment_chars, false);
        });
    }

    /// Removes the fragment with its '#'.
    auto remove_fragment() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.fragment.reset(); });
    }

private:
    friend struct detail::access;
    friend class segments_ref;
    friend class params_ref;

    /// The value of `text`, whose table, made by detail::parse_offsets, is `offsets`: for the results of assembly.
    uri(std::string text, const detail::offset_table& offsets) noexcept : uri_base{offsets}, m_text{std::move(text)} {}

    auto reset() noexcept -> void {
        m_text.clear();
        replace_offsets({});
    }

    [[nodiscard]] auto rewrite(const detail::uri_parts& parts) -> result<void>;

    /// A failed rewrite leaves the text as it was, or, after a defect of the library, empty: then the table becomes
    /// that of the empty text, which it already is when the text was empty before.
    auto after_failure() noexcept -> void {
        if (m_text.empty()) {
            replace_offsets({});
        }
    }

    template <class Edit> [[nodiscard]] auto edit(const Edit& change) -> result<void>;

    template <class Edit>
    [[nodiscard]] auto set_validated(detail::component c, std::string_view value, const Edit& change) -> result<void>;

    /// A removal never lengthens the text and keeps the order of what stays, so it is rewritten in place and cannot
    /// fail.
    // NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates
    template <class Edit> auto remove(const Edit& change) noexcept -> void {
        [[maybe_unused]] const result<void> removed = edit(change);
        assert(removed.has_value());
    }

    static auto set_user_part(detail::uri_parts& parts, const detail::piece& user) noexcept -> void {
        parts.has_authority = true;
        parts.user = user;
    }

    static auto set_password_part(detail::uri_parts& parts, const detail::piece& password) noexcept -> void {
        if (!parts.user) {
            set_user_part(parts, detail::piece{});
        }
        parts.password = password;
    }

    /// Splits `userinfo` as set_userinfo does; `make` makes each part a piece.
    template <class MakePiece>
    static auto set_userinfo_part(detail::uri_parts& parts, std::string_view userinfo, const MakePiece& make) noexcept
        -> void;

    static auto set_host_part(detail::uri_parts& parts, const detail::piece_seq& host) noexcept -> void {
        parts.has_authority = true;
        parts.host = host;
    }

    /// Sets the host to '[', `address` and ']', without copying `address`.
    [[nodiscard]] auto set_host_in_brackets(std::string_view address) -> result<void> {
        const detail::piece_list host{detail::piece{"["}, detail::piece{address}, detail::piece{"]"}};
        return edit([&host](detail::uri_parts& parts) -> void { set_host_part(parts, detail::piece_seq{host}); });
    }

    static auto remove_authority_part(detail::uri_parts& parts) noexcept -> void {
        parts.has_authority = false;
        parts.user.reset();
        parts.password.reset();
        parts.host = {};
        parts.port.reset();
    }

    static auto set_port_part(detail::uri_parts& parts, const detail::piece& port) noexcept -> void {
        parts.has_authority = true;
        parts.port = port;
    }

    /// For segments_ref.
    [[nodiscard]] auto rewrite_path(const detail::piece_list& path) -> result<void> {
        return edit([&path](detail::uri_parts& parts) -> void { parts.path = detail::piece_seq{path}; });
    }

    /// For params_ref: the query becomes `query`; without it, the query is removed.
    [[nodiscard]] auto rewrite_query(const detail::piece_list* query) -> result<void> {
        return edit([query](detail::uri_parts& parts) -> void {
            parts.query = query != nullptr ? std::optional<detail::piece_seq>{detail::piece_seq{*query}} : std::nullopt;
        });
    }

    /// For params_ref: the rewrite by key of detail::rewrite_params; the number of parameters removed.
    [[nodiscard]] auto rewrite_params(std::string_view key, const detail::piece_list* value, const query_rules& rules)
        -> result<std::size_t>;

    std::string m_text{};
};

} // namespace uripp

/// The hash of the text, equal to that of the view of the value.
template <> struct std::hash<uripp::uri> {
    auto operator()(const uripp::uri& uri) const noexcept -> std::size_t {
        return std::hash<uripp::uri_view>{}(uri.view());
    }
};

#include "uripp/impl/params_ref.ipp"
#include "uripp/impl/segments_ref.ipp"
#include "uripp/impl/uri.ipp"
