#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/params_ref.hpp"
#include "uripp/params_view.hpp"
#include "uripp/parse.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/segments_ref.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <array>
#include <cassert>
#include <charconv>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace uripp {

/// A URI reference that owns its text, to build and to modify. Its text always parses back into its components: an
/// original form given to a set_ function is validated, and invalid text fails without escaping; a decoded form is
/// percent-encoded; the components left alone keep their text. When the components alone would not parse back, the
/// path gets a prefix in front: "/" after an authority, "/." for a path that starts with "//" without one, and "./"
/// for a first segment with ':' without a scheme; path() includes it. A change that fails, with result_too_long
/// when the text would be longer than max_length, leaves the value unchanged. A change rewrites the text in place
/// when it fits the capacity, and otherwise allocates once, growing the capacity by at least half; removals never
/// allocate. Every change invalidates the string_views, views and iterators taken from the value before it.
class uri : public uri_base {
public:
    /// The empty relative reference.
    uri() noexcept = default;

    /// Parses `text` against `g`, as uripp::parse does, and copies it: one allocation.
    [[nodiscard]] static auto parse(
        std::string_view text, grammar g = grammar::uri_reference, parse_options options = {}) -> result<uri> {
        const result<uri_view> view = uripp::parse(text, g, options);
        if (!view) {
            return std::unexpected{view.error()};
        }
        return uri{*view};
    }

    /// A copy of the text of `view`, whose components it takes without parsing again: one allocation.
    explicit uri(uri_view view) : uri_base{detail::access::offsets_of(view)}, m_text{view.text()} {}

    uri(const uri& other) = default;

    /// Leaves `other` the empty reference.
    uri(uri&& other) noexcept : uri_base{offsets(other)}, m_text{std::move(other.m_text)} { other.reset(); }

    /// Reuses the capacity of this value when it is enough. On failure this value is unchanged.
    auto operator=(const uri& other) -> uri& {
        m_text = other.m_text;
        replace_offsets(offsets(other));
        return *this;
    }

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

    /// The whole text.
    [[nodiscard]] auto text() const noexcept -> std::string_view { return m_text; }

    /// A view of the text, with the same components.
    [[nodiscard]] auto view() const noexcept -> uri_view {
        return detail::access::construct<uri_view>(text(), offsets(*this));
    }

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

    /// The segments of the path, to read and to edit.
    [[nodiscard]] auto segments() noexcept -> segments_ref { return detail::access::construct<segments_ref>(*this); }

    /// The parameters of the query, to read and to edit, split, compared and encoded by `rules`.
    [[nodiscard]] auto params(const query_rules& rules = {}) noexcept -> params_ref {
        return detail::access::construct<params_ref>(*this, rules);
    }

    // Setting a component of the authority creates an authority when there is none, with an empty host.

    /// Sets the scheme; its case is kept. An empty scheme is missing_scheme.
    [[nodiscard]] auto set_scheme(std::string_view scheme) -> result<void> {
        return set_validated(detail::component::scheme, scheme,
            [scheme](detail::uri_parts& parts) -> void { parts.scheme = detail::piece{scheme}; });
    }

    auto remove_scheme() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.scheme.reset(); });
    }

    /// Sets the whole authority, its userinfo, host and port taken from `authority`.
    [[nodiscard]] auto set_authority(std::string_view authority) -> result<void> {
        const result<detail::authority_split> split = detail::split_authority(authority);
        if (!split) {
            return std::unexpected{split.error()};
        }
        const auto part = [authority](const detail::text_range& range) -> detail::piece {
            return detail::piece{authority.substr(range.begin, range.end - range.begin)};
        };
        return edit([&](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.user = split->user.transform(part);
            parts.password = split->password.transform(part);
            parts.host = part(split->host);
            parts.port = split->port.transform(part);
        });
    }

    /// Removes the authority, with its userinfo, host and port.
    auto remove_authority() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void {
            parts.has_authority = false;
            parts.user.reset();
            parts.password.reset();
            parts.host = detail::piece{};
            parts.port.reset();
        });
    }

    /// Sets the userinfo: the user up to the first ':', the password after it, if there is one.
    [[nodiscard]] auto set_userinfo(std::string_view userinfo) -> result<void> {
        return set_validated(detail::component::userinfo, userinfo, [userinfo](detail::uri_parts& parts) -> void {
            const std::size_t colon = userinfo.find(':');
            parts.has_authority = true;
            parts.user = detail::piece{userinfo.substr(0, colon)};
            parts.password = colon == std::string_view::npos
                ? std::nullopt
                : std::optional<detail::piece>{detail::piece{userinfo.substr(colon + 1)}};
        });
    }

    /// As set_userinfo, with the bytes encoded by userinfo_chars: ':' is not encoded, and still separates.
    [[nodiscard]] auto set_decoded_userinfo(std::string_view userinfo) -> result<void> {
        return edit([userinfo](detail::uri_parts& parts) -> void {
            const std::size_t colon = userinfo.find(':');
            parts.has_authority = true;
            parts.user = detail::piece::encoded(userinfo.substr(0, colon), userinfo_chars, false);
            parts.password = colon == std::string_view::npos ? std::nullopt
                                                             : std::optional<detail::piece>{detail::piece::encoded(
                                                                   userinfo.substr(colon + 1), userinfo_chars, false)};
        });
    }

    /// Removes the userinfo with its '@'.
    auto remove_userinfo() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void {
            parts.user.reset();
            parts.password.reset();
        });
    }

    /// Sets the user, which has no ':'; the password stays.
    [[nodiscard]] auto set_user(std::string_view user) -> result<void> {
        return set_validated(detail::component::user, user, [user](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.user = detail::piece{user};
        });
    }

    /// As set_user, with the bytes encoded by user_chars: ':' is encoded.
    [[nodiscard]] auto set_decoded_user(std::string_view user) -> result<void> {
        return edit([user](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.user = detail::piece::encoded(user, user_chars, false);
        });
    }

    /// Sets the password; without a userinfo, the user is empty.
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

    /// Sets the host: a host name, or an IP literal in brackets. Its kind is that of the text, as parsing decides it.
    [[nodiscard]] auto set_host(std::string_view host) -> result<void> {
        return set_validated(detail::component::host, host, [host](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.host = detail::piece{host};
        });
    }

    /// Sets the host to the host name `host`, encoded by host_name_chars. A byte that decoded_host() refuses, a
    /// control byte, a space, DEL or one of "/\?#@:[]%", is delimiter_in_decoded_host. An IP address is set with
    /// set_host_ipv4, set_host_ipv6 or set_host.
    [[nodiscard]] auto set_decoded_host(std::string_view host) -> result<void> {
        for (const char c : host) {
            if (detail::is_forbidden_in_decoded_host(c)) {
                return std::unexpected{error::delimiter_in_decoded_host};
            }
        }
        return edit([host](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.host = detail::piece::encoded(host, host_name_chars, false);
        });
    }

    /// Sets the host to the dotted decimal of `address`.
    [[nodiscard]] auto set_host_ipv4(const ipv4_address& address) -> result<void> {
        std::array<char, 15> text{};
        const char* const end = detail::write_ipv4(address, text.data());
        return set_host_text(std::string_view{text.data(), end});
    }

    /// Sets the host to the RFC 5952 text of `address` in brackets.
    [[nodiscard]] auto set_host_ipv6(const ipv6_address& address) -> result<void> {
        std::array<char, 41> text{};
        text[0] = '[';
        char* end = detail::write_ipv6(address, text.data() + 1);
        *end++ = ']';
        return set_host_text(std::string_view{text.data(), end});
    }

    /// Sets the port: digits, possibly none, as many as given.
    [[nodiscard]] auto set_port(std::string_view port) -> result<void> {
        return set_validated(detail::component::port, port, [port](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.port = detail::piece{port};
        });
    }

    /// Sets the port to the decimal digits of `number`, without leading zeros.
    [[nodiscard]] auto set_port_number(std::uint16_t number) -> result<void> {
        std::array<char, 5> digits{};
        const std::to_chars_result written = std::to_chars(digits.data(), digits.data() + digits.size(), number);
        const std::string_view port{digits.data(), written.ptr};
        return edit([port](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.port = detail::piece{port};
        });
    }

    /// Removes the port with the ':' before it.
    auto remove_port() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.port.reset(); });
    }

    /// Sets the path, which gets a prefix in front when it needs one.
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
    [[nodiscard]] auto set_path_absolute(bool absolute) -> result<bool> {
        const std::string_view path = this->path();
        if (path.starts_with('/') == absolute) {
            return true;
        }
        if (!absolute && has_authority() && path.size() > 1) {
            return false;
        }
        const result<void> changed = edit([path, absolute](detail::uri_parts& parts) -> void {
            parts.path = absolute ? detail::pieces{detail::piece{"/"}, detail::piece{path}}
                                  : detail::pieces{detail::piece{path.substr(1)}};
        });
        if (!changed) {
            return std::unexpected{changed.error()};
        }
        return true;
    }

    /// Sets the query; an empty one leaves "?".
    [[nodiscard]] auto set_query(std::string_view query) -> result<void> {
        return set_validated(detail::component::query, query,
            [query](detail::uri_parts& parts) -> void { parts.query = detail::pieces{detail::piece{query}}; });
    }

    /// As set_query, with the bytes encoded by query_chars: '&' and '=' are not encoded. A parameter is set with
    /// params().
    [[nodiscard]] auto set_decoded_query(std::string_view query) -> result<void> {
        return edit([query](detail::uri_parts& parts) -> void {
            parts.query = detail::pieces{detail::piece::encoded(query, query_chars, false)};
        });
    }

    /// Removes the query with its '?'.
    auto remove_query() noexcept -> void {
        remove([](detail::uri_parts& parts) -> void { parts.query.reset(); });
    }

    /// Sets the fragment; an empty one leaves "#".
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

    /// Rewrites the text to `parts` and takes the new table.
    [[nodiscard]] auto rewrite(const detail::uri_parts& parts) -> result<void> {
        const result<detail::offset_table> new_offsets = detail::rewrite(m_text, parts);
        if (!new_offsets) {
            after_failure();
            return std::unexpected{new_offsets.error()};
        }
        replace_offsets(*new_offsets);
        return {};
    }

    /// A failed rewrite leaves the text as it was, or, after a defect of the library, empty (design 8.6): then the
    /// table becomes that of the empty text, which it already is when the text was empty before.
    auto after_failure() noexcept -> void {
        if (m_text.empty()) {
            replace_offsets({});
        }
    }

    template <class Edit> [[nodiscard]] auto edit(const Edit& change) -> result<void> {
        detail::uri_parts parts = detail::parts_of(*this);
        change(parts);
        return rewrite(parts);
    }

    template <class Edit>
    [[nodiscard]] auto set_validated(detail::component c, std::string_view value, const Edit& change) -> result<void> {
        const result<void> valid = detail::validate_component(c, value);
        if (!valid) {
            return valid;
        }
        return edit(change);
    }

    /// A removal never lengthens the text and keeps the order of what stays, so it is rewritten in place and cannot
    /// fail (design D11).
    // NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates
    template <class Edit> auto remove(const Edit& change) noexcept -> void {
        [[maybe_unused]] const result<void> removed = edit(change);
        assert(removed.has_value());
    }

    [[nodiscard]] auto set_host_text(std::string_view host) -> result<void> {
        return edit([host](detail::uri_parts& parts) -> void {
            parts.has_authority = true;
            parts.host = detail::piece{host};
        });
    }

    static auto set_password_part(detail::uri_parts& parts, const detail::piece& password) noexcept -> void {
        parts.has_authority = true;
        if (!parts.user) {
            parts.user = detail::piece{};
        }
        parts.password = password;
    }

    /// For segments_ref: the path becomes `path`.
    [[nodiscard]] auto rewrite_path(const detail::pieces& path) -> result<void> {
        return edit([&path](detail::uri_parts& parts) -> void { parts.path = path; });
    }

    /// For params_ref: the query becomes `query`; without it, the query is removed.
    [[nodiscard]] auto rewrite_query(const detail::pieces* query) -> result<void> {
        return edit([query](detail::uri_parts& parts) -> void {
            parts.query = query != nullptr ? std::optional<detail::pieces>{*query} : std::nullopt;
        });
    }

    /// For params_ref: the rewrite by key of detail::rewrite_params; the number of parameters removed.
    [[nodiscard]] auto rewrite_params(std::string_view key, const detail::pieces* value, const query_rules& rules)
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

    std::string m_text;
};

// segments_ref

inline auto segments_ref::current() const noexcept -> segments_view { return std::as_const(*m_uri).segments(); }

inline auto segments_ref::begin() const noexcept -> iterator { return current().begin(); }

inline auto segments_ref::end() const noexcept -> iterator { return current().end(); }

inline auto segments_ref::empty() const noexcept -> bool { return current().empty(); }

inline auto segments_ref::size() const noexcept -> std::size_t { return current().size(); }

inline auto segments_ref::operator[](std::size_t i) const noexcept -> std::string_view { return current()[i]; }

inline auto segments_ref::is_absolute() const noexcept -> bool { return current().is_absolute(); }

inline auto segments_ref::decoded() const { return current().decoded(); }

inline auto segments_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view path = m_uri->path();
    if (pos == current().end()) {
        return path.size();
    }
    const char* const segment = (*pos).data();
    assert(!std::less<>{}(segment, path.data()) && !std::less<>{}(path.data() + path.size(), segment));
    return static_cast<std::size_t>(segment - path.data());
}

inline auto segments_ref::segment_at(std::size_t offset) const noexcept -> iterator {
    const std::string_view path = m_uri->path();
    const segments_view segments = current();
    for (iterator it = segments.begin(); it != segments.end(); ++it) {
        if (std::cmp_equal((*it).data() - path.data(), offset)) {
            return it;
        }
    }
    return segments.end();
}

inline auto segments_ref::rewrite(const detail::pieces& path, std::size_t focus) -> result<iterator> {
    detail::pieces new_path = path;
    // A relative path whose first segment became empty would start with '/' and read as absolute: "./" keeps it
    // relative (design D15).
    if (!is_absolute() && path.head().starts_with_slash) {
        new_path = detail::pieces{detail::piece{"./"}};
        for (const detail::piece& p : path) {
            new_path.push_back(p);
        }
        if (focus != detail::no_position) {
            focus += 2;
        }
    }
    const std::size_t length = new_path.length();
    const result<void> rewritten = m_uri->rewrite_path(new_path);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    if (focus == detail::no_position) {
        return end();
    }
    // The assembly adds a prefix in front of the path, and nothing else.
    return segment_at(focus + (m_uri->path().size() - length));
}

inline auto segments_ref::insert_piece(iterator pos, const detail::piece& segment) -> result<iterator> {
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(pos);
    if (pos != end()) {
        return rewrite(
            {detail::piece{path.substr(0, at)}, segment, detail::piece{"/"}, detail::piece{path.substr(at)}}, at);
    }
    if (empty()) {
        return rewrite({detail::piece{path}, segment}, path.size());
    }
    return rewrite({detail::piece{path}, detail::piece{"/"}, segment}, path.size() + 1);
}

inline auto segments_ref::replace_piece(iterator pos, const detail::piece& segment) -> result<iterator> {
    assert(pos != end());
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(pos);
    return rewrite({detail::piece{path.substr(0, at)}, segment, detail::piece{path.substr(at + (*pos).size())}}, at);
}

inline auto segments_ref::insert(iterator pos, std::string_view segment) -> result<iterator> {
    const result<void> valid = uripp::validate(segment, segment_chars);
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return insert_piece(pos, detail::piece{segment});
}

inline auto segments_ref::insert_decoded(iterator pos, std::string_view segment) -> result<iterator> {
    return insert_piece(pos, detail::piece::encoded(segment, segment_chars, false));
}

inline auto segments_ref::replace(iterator pos, std::string_view segment) -> result<iterator> {
    const result<void> valid = uripp::validate(segment, segment_chars);
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return replace_piece(pos, detail::piece{segment});
}

inline auto segments_ref::replace_decoded(iterator pos, std::string_view segment) -> result<iterator> {
    return replace_piece(pos, detail::piece::encoded(segment, segment_chars, false));
}

inline auto segments_ref::push_back(std::string_view segment) -> result<void> {
    const result<iterator> inserted = insert(end(), segment);
    if (!inserted) {
        return std::unexpected{inserted.error()};
    }
    return {};
}

inline auto segments_ref::push_back_decoded(std::string_view segment) -> result<void> {
    const result<iterator> inserted = insert_decoded(end(), segment);
    if (!inserted) {
        return std::unexpected{inserted.error()};
    }
    return {};
}

inline auto segments_ref::erase(iterator pos) noexcept -> iterator {
    assert(pos != end());
    iterator next = pos;
    ++next;
    return erase(pos, next);
}

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto segments_ref::erase(iterator first, iterator last) noexcept -> iterator {
    if (first == last) {
        return last;
    }
    const std::string_view path = m_uri->path();
    const std::size_t from = offset_of(first);
    const std::size_t to = offset_of(last);
    const bool to_end = last == end();
    // Erasing never lengthens the text, so it cannot fail, and is rewritten in place (design 6.3).
    result<iterator> rewritten = end();
    if (first == begin() && to_end) {
        rewritten = rewrite({detail::piece{path.substr(0, is_absolute() ? 1 : 0)}}, detail::no_position);
    } else if (!to_end) {
        rewritten = rewrite({detail::piece{path.substr(0, from)}, detail::piece{path.substr(to)}}, from);
    } else {
        // The segments up to the last go, with the '/' before the first of them.
        rewritten = rewrite({detail::piece{path.substr(0, from - 1)}}, detail::no_position);
    }
    assert(rewritten.has_value());
    return rewritten.value_or(end());
}

inline auto segments_ref::pop_back() noexcept -> void {
    assert(!empty());
    iterator last = begin();
    for (iterator it = last; it != end(); ++it) {
        last = it;
    }
    erase(last, end());
}

inline auto segments_ref::clear() noexcept -> void {
    if (empty()) {
        return;
    }
    erase(begin(), end());
}

// params_ref

inline auto params_ref::current() const noexcept -> params_view { return std::as_const(*m_uri).params(m_rules); }

inline auto params_ref::begin() const noexcept -> iterator { return current().begin(); }

inline auto params_ref::end() const noexcept -> iterator { return current().end(); }

inline auto params_ref::empty() const noexcept -> bool { return current().empty(); }

inline auto params_ref::size() const noexcept -> std::size_t { return current().size(); }

inline auto params_ref::operator[](std::size_t i) const noexcept -> param_view { return current()[i]; }

inline auto params_ref::find(std::string_view key) const noexcept -> iterator { return current().find(key); }

inline auto params_ref::find_all(std::string_view key) const { return current().find_all(key); }

inline auto params_ref::contains(std::string_view key) const noexcept -> bool { return current().contains(key); }

inline auto params_ref::to_vector() const -> result<std::vector<param_view>> { return current().to_vector(); }

inline auto params_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view query = m_uri->query();
    if (pos == end()) {
        return query.size();
    }
    const char* const param = (*pos).text().data();
    assert(!std::less<>{}(param, query.data()) && !std::less<>{}(query.data() + query.size(), param));
    return static_cast<std::size_t>(param - query.data());
}

inline auto params_ref::param_at(std::size_t offset) const noexcept -> iterator {
    const std::string_view query = m_uri->query();
    const params_view params = current();
    for (iterator it = params.begin(); it != params.end(); ++it) {
        if (std::cmp_equal((*it).text().data() - query.data(), offset)) {
            return it;
        }
    }
    return params.end();
}

inline auto params_ref::separators() const noexcept -> charset {
    return m_rules.semicolon_separator ? charset{"&;"} : charset{"&"};
}

inline auto params_ref::encoded(std::string_view bytes) const noexcept -> detail::piece {
    const charset allowed = m_rules.semicolon_separator ? param_chars - charset{";"} : param_chars;
    return detail::piece::encoded(bytes, allowed, m_rules.plus_as_space);
}

inline auto params_ref::validate(std::string_view key, std::optional<std::string_view> value) const noexcept
    -> result<void> {
    const result<void> valid_key = uripp::validate(key, query_chars - separators() - charset{"="});
    if (!valid_key || !value) {
        return valid_key;
    }
    return uripp::validate(*value, query_chars - separators());
}

inline auto params_ref::param(const detail::piece& key, const std::optional<detail::piece>& value) noexcept
    -> detail::pieces {
    if (!value) {
        return {key};
    }
    return {key, detail::piece{"="}, *value};
}

inline auto params_ref::rewrite(const detail::pieces* query, std::size_t focus) -> result<iterator> {
    const result<void> rewritten = m_uri->rewrite_query(query);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    return focus == detail::no_position ? end() : param_at(focus);
}

inline auto params_ref::insert_param(iterator pos, const detail::pieces& param) -> result<iterator> {
    const std::string_view query = m_uri->query();
    detail::pieces new_query;
    if (pos != end()) {
        const std::size_t at = offset_of(pos);
        new_query.push_back(detail::piece{query.substr(0, at)});
        for (const detail::piece& p : param) {
            new_query.push_back(p);
        }
        new_query.push_back(detail::piece{"&"});
        new_query.push_back(detail::piece{query.substr(at)});
        return rewrite(&new_query, at);
    }
    if (empty()) {
        return rewrite(&param, 0);
    }
    new_query.push_back(detail::piece{query});
    new_query.push_back(detail::piece{"&"});
    for (const detail::piece& p : param) {
        new_query.push_back(p);
    }
    return rewrite(&new_query, query.size() + 1);
}

inline auto params_ref::replace_param(iterator pos, const detail::pieces& param) -> result<iterator> {
    assert(pos != end());
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    detail::pieces new_query{detail::piece{query.substr(0, at)}};
    for (const detail::piece& p : param) {
        new_query.push_back(p);
    }
    new_query.push_back(detail::piece{query.substr(at + (*pos).text().size())});
    return rewrite(&new_query, at);
}

inline auto params_ref::append(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
    return insert(end(), key, value);
}

inline auto params_ref::append_decoded(std::string_view key, std::optional<std::string_view> value)
    -> result<iterator> {
    return insert_decoded(end(), key, value);
}

inline auto params_ref::insert(iterator pos, std::string_view key, std::optional<std::string_view> value)
    -> result<iterator> {
    const result<void> valid = validate(key, value);
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return insert_param(pos, param(detail::piece{key}, value.transform([](std::string_view v) -> detail::piece {
        return detail::piece{v};
    })));
}

inline auto params_ref::insert_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
    -> result<iterator> {
    return insert_param(
        pos, param(encoded(key), value.transform([this](std::string_view v) -> detail::piece { return encoded(v); })));
}

inline auto params_ref::replace(iterator pos, std::string_view key, std::optional<std::string_view> value)
    -> result<iterator> {
    const result<void> valid = validate(key, value);
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return replace_param(pos, param(detail::piece{key}, value.transform([](std::string_view v) -> detail::piece {
        return detail::piece{v};
    })));
}

inline auto params_ref::replace_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
    -> result<iterator> {
    return replace_param(
        pos, param(encoded(key), value.transform([this](std::string_view v) -> detail::piece { return encoded(v); })));
}

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto params_ref::erase(iterator pos) noexcept -> iterator {
    assert(pos != end());
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    iterator next = pos;
    ++next;
    // Erasing never lengthens the text, so it cannot fail, and is rewritten in place (design 7.3). A query left
    // empty by erasing goes with its '?' (design D8).
    result<iterator> rewritten = end();
    if (next != end()) {
        const detail::pieces new_query{
            detail::piece{query.substr(0, at)}, detail::piece{query.substr(offset_of(next))}};
        rewritten = rewrite(new_query.length() > 0 ? &new_query : nullptr, at);
    } else if (pos != begin()) {
        // The last parameter goes with the separator before it.
        const detail::pieces new_query{detail::piece{query.substr(0, at - 1)}};
        rewritten = rewrite(new_query.length() > 0 ? &new_query : nullptr, detail::no_position);
    } else {
        rewritten = rewrite(nullptr, detail::no_position);
    }
    assert(rewritten.has_value());
    return rewritten.value_or(end());
}

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates
inline auto params_ref::erase(std::string_view key) noexcept -> std::size_t {
    const result<std::size_t> erased = m_uri->rewrite_params(key, nullptr, m_rules);
    assert(erased.has_value());
    return erased.value_or(0);
}

inline auto params_ref::set_param(std::string_view key, const std::optional<detail::piece>& value) -> result<iterator> {
    const iterator found = find(key);
    if (found == end()) {
        return insert_param(end(), param(encoded(key), value));
    }
    // The first match does not move: the parameters before it stay as they are.
    const std::size_t at = offset_of(found);
    const detail::pieces new_value = value ? detail::pieces{detail::piece{"="}, *value} : detail::pieces{};
    const result<std::size_t> rewritten = m_uri->rewrite_params(key, &new_value, m_rules);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    return param_at(at);
}

inline auto params_ref::set(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
    if (value) {
        const result<void> valid = uripp::validate(*value, query_chars - separators());
        if (!valid) {
            return std::unexpected{valid.error()};
        }
    }
    return set_param(key, value.transform([](std::string_view v) -> detail::piece { return detail::piece{v}; }));
}

inline auto params_ref::set_decoded(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
    return set_param(key, value.transform([this](std::string_view v) -> detail::piece { return encoded(v); }));
}

inline auto params_ref::clear() noexcept -> void { m_uri->remove_query(); }

} // namespace uripp

/// The hash of the text, equal to that of the view of the value.
template <> struct std::hash<uripp::uri> {
    auto operator()(const uripp::uri& uri) const noexcept -> std::size_t {
        return std::hash<uripp::uri_view>{}(uri.view());
    }
};
