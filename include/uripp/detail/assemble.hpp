#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <expected>
#include <functional>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace uripp::detail {

/// a + b, or the largest std::size_t when the sum does not fit one.
constexpr auto saturating_add(std::size_t a, std::size_t b) noexcept -> std::size_t {
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    return b > largest - a ? largest : a + b;
}

/// Whether `part` starts in `text`. std::less orders pointers into different objects, which the built-in < does not.
inline auto starts_in(std::string_view part, std::string_view text) noexcept -> bool {
    const std::less<> less;
    return !less(part.data(), text.data()) && less(part.data(), text.data() + text.size());
}

/// Whether `part` and `text` share a byte.
inline auto overlaps(std::string_view part, std::string_view text) noexcept -> bool {
    const std::less<> less;
    return !part.empty() && !text.empty() && less(part.data(), text.data() + text.size()) &&
        less(text.data(), part.data() + part.size());
}

/// A part of an assembled text: text written as it is, or bytes written percent-encoded. It refers to its source,
/// which must stay valid while it is used.
class piece {
public:
    constexpr piece() noexcept = default;

    /// Text written as it is.
    constexpr explicit piece(std::string_view text) noexcept : m_source{text}, m_length{text.size()} {}

    /// `bytes` written as encode() writes them with `allowed` and `space_as_plus`.
    [[nodiscard]] static constexpr auto encoded(
        std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept -> piece {
        piece p{bytes};
        p.m_length = encoded_length(bytes, allowed, space_as_plus);
        p.m_allowed = allowed;
        p.m_encoded = true;
        p.m_space_as_plus = space_as_plus;
        return p;
    }

    /// The number of bytes it writes; the largest std::size_t when that does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t { return m_length; }

    [[nodiscard]] constexpr auto is_encoded() const noexcept -> bool { return m_encoded; }

    /// The text, or the bytes to encode.
    [[nodiscard]] constexpr auto source() const noexcept -> std::string_view { return m_source; }

    /// Writes it at `out`, which has length() writable bytes that do not overlap the source, and returns the end.
    auto write(char* out) const noexcept -> char* {
        if (m_encoded) {
            return encode_into(out, m_source, m_allowed, m_space_as_plus);
        }
        if (!m_source.empty()) {
            std::memcpy(out, m_source.data(), m_source.size());
        }
        return out + m_source.size();
    }

    /// Gives the bytes it writes to `scanner`, from the left, until the scanner is done.
    constexpr auto scan(path_head_scanner& scanner) const noexcept -> void {
        for (std::size_t i = 0; i < m_source.size() && !scanner.done(); ++i) {
            const char c = m_source[i];
            switch (m_encoded ? encoding_of(c, m_allowed, m_space_as_plus) : byte_encoding::literal) {
            case byte_encoding::plus:
                scanner.add('+');
                break;
            case byte_encoding::literal:
                scanner.add(c);
                break;
            case byte_encoding::percent: {
                const unsigned int b = static_cast<unsigned char>(c);
                scanner.add('%');
                scanner.add(hex_upper(b >> 4U));
                scanner.add(hex_upper(b & 0xFU));
                break;
            }
            }
        }
    }

private:
    std::string_view m_source{};
    std::size_t m_length{};
    charset m_allowed{};
    bool m_encoded{};
    bool m_space_as_plus{};
};

/// Up to 8 pieces in order, held without allocation.
class pieces {
public:
    static constexpr std::size_t capacity = 8;

    constexpr pieces() noexcept = default;

    constexpr pieces(std::initializer_list<piece> list) noexcept {
        for (const piece& p : list) {
            push_back(p);
        }
    }

    /// Precondition: count() < capacity, checked by assert; without it, the piece is dropped.
    constexpr auto push_back(const piece& p) noexcept -> void {
        assert(m_count < capacity);
        if (m_count < capacity) {
            m_items[m_count++] = p;
        }
    }

    [[nodiscard]] constexpr auto begin() const noexcept -> const piece* { return m_items.data(); }

    [[nodiscard]] constexpr auto end() const noexcept -> const piece* { return m_items.data() + m_count; }

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    /// The number of bytes they write; the largest std::size_t when that does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t {
        std::size_t total = 0;
        for (const piece& p : *this) {
            total = saturating_add(total, p.length());
        }
        return total;
    }

    /// The head of the path they write, as path_head_of gives it, found without writing the path.
    [[nodiscard]] constexpr auto head() const noexcept -> path_head {
        path_head_scanner scanner;
        for (const piece& p : *this) {
            if (scanner.done()) {
                break;
            }
            p.scan(scanner);
        }
        return scanner.head();
    }

private:
    std::array<piece, capacity> m_items{};
    std::size_t m_count{};
};

/// The components of a URI reference to assemble. Each piece must write text of the syntax of its component: text
/// pieces are validated, encoded pieces are made so by their character set. Without an authority, user, password
/// and port are empty and the host is empty; with a password there is a user.
struct uri_parts {
    std::optional<piece> scheme{};
    bool has_authority{};
    /// There is a userinfo exactly when there is a user.
    std::optional<piece> user{};
    std::optional<piece> password{};
    piece host{};
    std::optional<piece> port{};
    /// Without the prefix that the assembly adds.
    pieces path{};
    std::optional<pieces> query{};
    std::optional<piece> fragment{};
};

/// The components of a URI object, as text pieces that refer to its text; its path includes any prefix it has.
template <class Uri> constexpr auto parts_of(const Uri& uri) noexcept -> uri_parts {
    uri_parts parts{.has_authority = uri.has_authority(), .host = piece{uri.host()}, .path = {piece{uri.path()}}};
    if (uri.has_scheme()) {
        parts.scheme = piece{uri.scheme()};
    }
    if (uri.has_userinfo()) {
        parts.user = piece{uri.user()};
    }
    if (uri.has_password()) {
        parts.password = piece{uri.password()};
    }
    if (uri.has_port()) {
        parts.port = piece{uri.port()};
    }
    if (uri.has_query()) {
        parts.query = pieces{piece{uri.query()}};
    }
    if (uri.has_fragment()) {
        parts.fragment = piece{uri.fragment()};
    }
    return parts;
}

/// Whether each component exists in a text, and its bytes there when it does, indexed by component.
using component_extents = std::array<std::optional<text_range>, 10>;

constexpr auto extent_index(component c) noexcept -> std::size_t { return static_cast<std::size_t>(c); }

/// Whether `offsets`, the table of a text of `size` bytes, puts each component where `extents` says.
constexpr auto matches(const offset_table& offsets, std::size_t size, const component_extents& extents) noexcept
    -> bool {
    for (std::size_t i = 0; i < extents.size(); ++i) {
        const auto c = static_cast<component>(i);
        if (offsets.has(c, size) != extents[i].has_value()) {
            return false;
        }
        if (extents[i].has_value() && offsets.range(c, size) != *extents[i]) {
            return false;
        }
    }
    return true;
}

/// A piece of an assembled text, and where it starts there.
struct layout_item {
    piece content{};
    std::size_t at{};
};

/// Where the pieces of an assembled text go, and where its components are, worked out before any byte is written
/// (design 8.3). Empty pieces are left out.
class layout {
public:
    static constexpr std::size_t capacity = 32;

    constexpr explicit layout(const uri_parts& parts) noexcept {
        if (parts.scheme) {
            mark(component::scheme, add(*parts.scheme));
            add(piece{":"});
        }
        if (parts.has_authority) {
            add(piece{"//"});
            const std::size_t authority_begin = m_length;
            if (parts.user) {
                const text_range user = add(*parts.user);
                mark(component::user, user);
                std::size_t userinfo_end = user.end;
                if (parts.password) {
                    add(piece{":"});
                    const text_range password = add(*parts.password);
                    mark(component::password, password);
                    userinfo_end = password.end;
                }
                mark(component::userinfo, text_range{.begin = user.begin, .end = userinfo_end});
                add(piece{"@"});
            }
            mark(component::host, add(parts.host));
            if (parts.port) {
                add(piece{":"});
                mark(component::port, add(*parts.port));
            }
            mark(component::authority, text_range{.begin = authority_begin, .end = m_length});
        }
        // The prefix is part of the path, as it is of the original form of the path.
        const std::size_t path_begin = m_length;
        add(piece{legality_prefix(parts.scheme.has_value(), parts.has_authority, parts.path.head())});
        for (const piece& p : parts.path) {
            add(p);
        }
        mark(component::path, text_range{.begin = path_begin, .end = m_length});
        if (parts.query) {
            add(piece{"?"});
            const std::size_t query_begin = m_length;
            for (const piece& p : *parts.query) {
                add(p);
            }
            mark(component::query, text_range{.begin = query_begin, .end = m_length});
        }
        if (parts.fragment) {
            add(piece{"#"});
            mark(component::fragment, add(*parts.fragment));
        }
    }

    /// The length of the text; the largest std::size_t when that does not fit one, and then the positions mean
    /// nothing.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t { return m_length; }

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    [[nodiscard]] constexpr auto operator[](std::size_t k) const noexcept -> const layout_item& { return m_items[k]; }

    [[nodiscard]] constexpr auto extents() const noexcept -> const component_extents& { return m_extents; }

private:
    constexpr auto add(const piece& p) noexcept -> text_range {
        const std::size_t at = m_length;
        m_length = saturating_add(m_length, p.length());
        if (p.length() > 0) {
            assert(m_count < capacity);
            if (m_count < capacity) {
                m_items[m_count++] = layout_item{.content = p, .at = at};
            }
        }
        return text_range{.begin = at, .end = m_length};
    }

    constexpr auto mark(component c, const text_range& range) noexcept -> void { m_extents[extent_index(c)] = range; }

    std::array<layout_item, capacity> m_items{};
    std::size_t m_count{};
    std::size_t m_length{};
    component_extents m_extents{};
};

/// Writes the text of `plan` into the empty `out`: one allocation, none when `out` has the capacity already.
inline auto write_layout(std::string& out, const layout& plan) -> void {
    out.resize_and_overwrite(plan.length(), [&plan](char* buffer, std::size_t size) noexcept -> std::size_t {
        for (std::size_t k = 0; k < plan.count(); ++k) {
            plan[k].content.write(buffer + plan[k].at);
        }
        return size;
    });
}

/// Parses text that the library has assembled, and checks that the components are where the assembly put them
/// (design 8.6). Either failing is a defect of the library, which assert catches; without assert, a failed parse
/// returns its error.
inline auto parse_assembled(std::string_view text, [[maybe_unused]] const component_extents& extents) noexcept
    -> result<offset_table> {
    const result<offset_table> offsets = parse_offsets(text, grammar::uri_reference, max_length);
    assert(offsets.has_value());
    assert(!offsets.has_value() || matches(*offsets, text.size(), extents));
    return offsets;
}

/// Text assembled without the limit of a URI value, and where its components are.
struct concatenated {
    std::string text;
    component_extents components{};
};

/// Assembles `parts` into a new string whose capacity is its length. It checks no length: when the length does not
/// fit a std::string, std::string throws std::length_error.
inline auto concat(const uri_parts& parts) -> concatenated {
    const layout plan{parts};
    concatenated out{.text = {}, .components = plan.extents()};
    write_layout(out.text, plan);
    return out;
}

/// A text the library assembled, and its offset table.
struct assembled {
    std::string text;
    offset_table offsets{};
};

/// Assembles `parts` into a new string whose capacity is its length, and parses it. Fails with result_too_long,
/// before it allocates, when the text would be longer than max_length.
inline auto assemble(const uri_parts& parts) -> result<assembled> {
    const layout plan{parts};
    if (plan.length() > max_length) {
        return std::unexpected{error::result_too_long};
    }
    std::string text;
    write_layout(text, plan);
    const result<offset_table> offsets = parse_assembled(text, plan.extents());
    if (!offsets) {
        return std::unexpected{offsets.error()};
    }
    return assembled{.text = std::move(text), .offsets = *offsets};
}

/// The capacity of a new buffer for a text of `size` bytes that replaces `text` (design 8.4): that of `text` when
/// the size fits it; otherwise at least half as much again, so that a run of edits that lengthen the text allocates
/// a number of times that grows with the logarithm of the length, but never more than a URI value or a std::string
/// can hold, so that growing cannot fail by itself.
inline auto grown_capacity(const std::string& text, std::size_t size) noexcept -> std::size_t {
    const std::size_t capacity = text.capacity();
    if (size <= capacity) {
        return capacity;
    }
    return std::max(size, std::min({capacity + (capacity / 2), max_length, text.max_size()}));
}

/// Rewrites `text`, the text of a URI value, to the assembly of `parts`, whose pieces may refer to `text`, and
/// returns the new offset table (design 8.4). In place when the new text fits the capacity, the pieces that refer to
/// `text` do so in order and without overlap, and no encoded piece refers to it; otherwise in a new buffer, which is
/// the only allocation. Fails with result_too_long, leaving `text` unchanged, when the new text would be longer than
/// max_length.
inline auto rewrite(std::string& text, const uri_parts& parts) -> result<offset_table> {
    const layout plan{parts};
    const std::size_t size = plan.length();
    if (size > max_length) {
        return std::unexpected{error::result_too_long};
    }

    // A kept item takes its bytes from the text, at from[k]; any other item is new.
    std::array<std::size_t, layout::capacity> from{};
    bool in_place = size <= text.capacity();
    std::size_t kept_end = 0;
    for (std::size_t k = 0; k < plan.count(); ++k) {
        const piece& p = plan[k].content;
        from[k] = no_position;
        if (p.is_encoded()) {
            in_place = in_place && !overlaps(p.source(), text);
        } else if (starts_in(p.source(), text)) {
            from[k] = static_cast<std::size_t>(p.source().data() - text.data());
            assert(from[k] + p.length() <= text.size());
            in_place = in_place && from[k] >= kept_end;
            kept_end = from[k] + p.length();
        }
    }

    if (in_place) {
        text.resize_and_overwrite(std::max(text.size(), size), [&](char* buffer, std::size_t) noexcept -> std::size_t {
            // Each kept item is read before anything is written over it: those that move left go first, from the
            // left; those that move right next, from the right; the new items last.
            for (std::size_t k = 0; k < plan.count(); ++k) {
                if (from[k] != no_position && plan[k].at <= from[k]) {
                    std::memmove(buffer + plan[k].at, buffer + from[k], plan[k].content.length());
                }
            }
            for (std::size_t k = plan.count(); k-- > 0;) {
                if (from[k] != no_position && plan[k].at > from[k]) {
                    std::memmove(buffer + plan[k].at, buffer + from[k], plan[k].content.length());
                }
            }
            for (std::size_t k = 0; k < plan.count(); ++k) {
                if (from[k] == no_position) {
                    plan[k].content.write(buffer + plan[k].at);
                }
            }
            return size;
        });
        const result<offset_table> offsets = parse_assembled(text, plan.extents());
        if (!offsets) {
            // No table fits the rewritten text, so it is emptied (design 8.6).
            text.clear();
        }
        return offsets;
    }

    std::string out;
    out.reserve(grown_capacity(text, size));
    write_layout(out, plan);
    const result<offset_table> offsets = parse_assembled(out, plan.extents());
    if (offsets) {
        text.swap(out);
    }
    return offsets;
}

/// What the first pass of a rewrite by key finds in a query (design 8.5).
struct key_matches {
    std::size_t count{};
    /// Where the first and the last matching parameters start in the query; no_position without a match.
    std::size_t first{no_position};
    std::size_t last{no_position};
    std::size_t last_key_size{};
};

/// The parameters of `query` whose decoded key is `key` under `rules`, compared as params_view::find compares them.
inline auto find_key_matches(std::string_view query, const query_rules& rules, std::string_view key) noexcept
    -> key_matches {
    key_matches found;
    for (const param_view p : access::construct<params_view>(query, rules)) {
        if (decoded_equals(p.key(), key, rules.plus_as_space, rules.case_insensitive_keys)) {
            const auto begin = static_cast<std::size_t>(p.text().data() - query.data());
            if (found.count == 0) {
                found.first = begin;
            }
            found.last = begin;
            found.last_key_size = p.key().size();
            ++found.count;
        }
    }
    return found;
}

/// Goes through the parameters of `query` that a rewrite by key keeps, in order: those that do not match, and with
/// `keep_first` the first match. Before each kept parameter but the first, it calls on_separator with the separator
/// that followed the kept parameter before it; for each, on_param(begin, parameter, is_first_match). It reads every
/// byte of the query before the call that may write over it, when calls write only before the parameter they are
/// given, so the query can be compacted in place as it goes. It reads not the key of the rewrite, which may lie in
/// the query, but the key of the last match, which lies after every parameter it compares: a parameter between the
/// first and the last match matches when its key decodes as that one does. Returns the number of kept parameters.
/// Precondition: matches.count > 0.
template <class OnSeparator, class OnParam>
auto walk_kept_params(std::string_view query, const query_rules& rules, const key_matches& matches, bool keep_first,
    OnSeparator on_separator, OnParam on_param) noexcept -> std::size_t {
    assert(matches.count > 0);
    const std::string_view last_key{query.data() + matches.last, matches.last_key_size};
    std::size_t kept = 0;
    char separator = '\0';
    for (const param_view p : access::construct<params_view>(query, rules)) {
        const auto begin = static_cast<std::size_t>(p.text().data() - query.data());
        const bool first_match = begin == matches.first;
        const bool match = first_match || begin == matches.last ||
            (matches.first < begin && begin < matches.last &&
                decoded_texts_equal(p.key(), last_key, rules.plus_as_space, rules.case_insensitive_keys));
        if (match && !(first_match && keep_first)) {
            continue;
        }
        const std::size_t end = begin + p.text().size();
        const char next_separator = end < query.size() ? query[end] : '\0';
        if (kept > 0) {
            on_separator(separator);
        }
        on_param(begin, p, first_match);
        ++kept;
        separator = next_separator;
    }
    return kept;
}

/// The result of a rewrite by key: the new offset table, and the number of parameters removed.
struct params_rewritten {
    offset_table offsets{};
    std::size_t erased{};
};

/// Rewrites the query of `text`, whose offset table is `offsets`, by the decoded key `key` under `rules`
/// (design 8.5). Without `value`, it removes every parameter whose key matches, and the query with its '?' when its
/// text would be empty. With `value`, the pieces that replace what follows the key of the first match ("=" and a value,
/// or nothing), it keeps that parameter with its key text and removes the other matches. Without a match it changes
/// nothing. Each kept parameter keeps the separator that followed it, but the last. Removing is done in place and
/// never allocates; setting is done in place when no value piece refers to `text` and the new text fits the
/// capacity, and otherwise in a new buffer. Fails with result_too_long, leaving `text` unchanged, when the new text
/// would be longer than max_length.
inline auto rewrite_params(std::string& text, const offset_table& offsets, const query_rules& rules,
    std::string_view key, const pieces* value) -> result<params_rewritten> {
    const std::size_t size = text.size();
    if (!offsets.has(component::query, size)) {
        return params_rewritten{.offsets = offsets, .erased = 0};
    }
    const text_range query = offsets.range(component::query, size);
    const std::string_view old_query{text.data() + query.begin, query.end - query.begin};
    const key_matches found = find_key_matches(old_query, rules, key);
    if (found.count == 0) {
        return params_rewritten{.offsets = offsets, .erased = 0};
    }
    const bool keep_first = value != nullptr;
    const std::size_t value_length = keep_first ? value->length() : 0;

    std::size_t query_length = 0;
    const std::size_t kept = walk_kept_params(
        old_query, rules, found, keep_first, [&](char) -> void { ++query_length; },
        [&](std::size_t, const param_view& p, bool first_match) -> void {
            query_length = saturating_add(
                query_length, first_match ? saturating_add(p.key().size(), value_length) : p.text().size());
        });
    // The '#' and the fragment.
    const std::size_t tail = size - query.end;
    // Removing that leaves the query empty removes it with its '?' (design D8); setting keeps the parameter it sets.
    const bool query_removed = kept == 0 || (!keep_first && query_length == 0);
    const std::size_t query_end = query_removed ? query.begin - 1 : saturating_add(query.begin, query_length);
    const std::size_t new_size = saturating_add(query_end, tail);
    if (new_size > max_length) {
        return std::unexpected{error::result_too_long};
    }

    component_extents extents{};
    for (std::size_t i = 0; i <= extent_index(component::path); ++i) {
        const auto c = static_cast<component>(i);
        if (offsets.has(c, size)) {
            extents[i] = offsets.range(c, size);
        }
    }
    if (!query_removed) {
        extents[extent_index(component::query)] = text_range{.begin = query.begin, .end = query_end};
    }
    if (tail > 0) {
        extents[extent_index(component::fragment)] = text_range{.begin = query_end + 1, .end = new_size};
    }
    const std::size_t erased = keep_first ? found.count - 1 : found.count;

    const auto finish_in_place = [&]() -> result<params_rewritten> {
        const result<offset_table> new_offsets = parse_assembled(text, extents);
        if (!new_offsets) {
            // No table fits the rewritten text, so it is emptied (design 8.6).
            text.clear();
            return std::unexpected{new_offsets.error()};
        }
        return params_rewritten{.offsets = *new_offsets, .erased = erased};
    };

    if (!keep_first) {
        // Every kept parameter moves left or stays: one pass from the left, then the fragment.
        char* const buffer = text.data();
        std::size_t w = query.begin;
        walk_kept_params(
            old_query, rules, found, false, [&](char c) -> void { buffer[w++] = c; },
            [&](std::size_t begin, const param_view& p, bool) -> void {
                std::memmove(buffer + w, buffer + query.begin + begin, p.text().size());
                w += p.text().size();
            });
        std::memmove(buffer + query_end, buffer + query.end, tail);
        text.resize(new_size);
        return finish_in_place();
    }

    bool in_place = new_size <= text.capacity();
    for (const piece& p : *value) {
        in_place = in_place && !overlaps(p.source(), text);
    }
    if (in_place) {
        text.resize_and_overwrite(std::max(size, new_size), [&](char* buffer, std::size_t) noexcept -> std::size_t {
            // First remove the other matches, all after the first one, which does not move; then replace its value,
            // moving what follows it once.
            const std::string_view q{buffer + query.begin, query.end - query.begin};
            std::size_t w = query.begin;
            std::size_t value_begin = 0;
            std::size_t value_end = 0;
            walk_kept_params(
                q, rules, found, true, [&](char c) -> void { buffer[w++] = c; },
                [&](std::size_t begin, const param_view& p, bool first_match) -> void {
                    std::memmove(buffer + w, buffer + query.begin + begin, p.text().size());
                    if (first_match) {
                        value_begin = w + p.key().size();
                        value_end = w + p.text().size();
                    }
                    w += p.text().size();
                });
            std::memmove(buffer + w, buffer + query.end, tail);
            const std::size_t compacted = w + tail;
            std::memmove(buffer + value_begin + value_length, buffer + value_end, compacted - value_end);
            char* out = buffer + value_begin;
            for (const piece& v : *value) {
                out = v.write(out);
            }
            return new_size;
        });
        return finish_in_place();
    }

    std::string out;
    out.reserve(grown_capacity(text, new_size));
    out.resize_and_overwrite(new_size, [&](char* buffer, std::size_t) noexcept -> std::size_t {
        std::memcpy(buffer, text.data(), query.begin);
        char* o = buffer + query.begin;
        walk_kept_params(
            old_query, rules, found, true, [&](char c) -> void { *o++ = c; },
            [&](std::size_t, const param_view& p, bool first_match) -> void {
                const std::string_view kept_text = first_match ? p.key() : p.text();
                std::memcpy(o, kept_text.data(), kept_text.size());
                o += kept_text.size();
                if (first_match) {
                    for (const piece& v : *value) {
                        o = v.write(o);
                    }
                }
            });
        std::memcpy(o, text.data() + query.end, tail);
        return new_size;
    });
    const result<offset_table> new_offsets = parse_assembled(out, extents);
    if (!new_offsets) {
        return std::unexpected{new_offsets.error()};
    }
    text.swap(out);
    return params_rewritten{.offsets = *new_offsets, .erased = erased};
}

} // namespace uripp::detail
