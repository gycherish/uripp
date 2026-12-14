#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/normalized_parts.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"

#include <array>
#include <cassert>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace uripp::detail {

template <class Visit>
constexpr auto for_each_normalized_byte(std::string_view text, const byte_rules& rules, const Visit& visit) noexcept
    -> void {
    for_each_percent_normalized(
        text, rules.decode_unreserved, rules.uppercase_hex, [&rules, &visit](char c, bool encoded) noexcept -> void {
            visit(rules.lowercase && !encoded ? ascii_to_lower(c) : c);
        });
}

constexpr auto rewrites(std::string_view text, const byte_rules& rules) noexcept -> bool {
    std::size_t i = 0;
    bool same = true;
    for_each_normalized_byte(text, rules, [&text, &i, &same](char c) noexcept -> void {
        same = same && i < text.size() && text[i] == c;
        ++i;
    });
    return !same || i != text.size();
}

constexpr auto normalization_plan::changes_nothing() const noexcept -> bool {
    for (const bool c : changed) {
        if (c) {
            return false;
        }
    }
    return !host_canonicalized && !removes_port && !slashes_path && !removes_dot_segments;
}

template <class Uri>
constexpr auto scheme_entry(const Uri& u, const normalize_steps& steps) noexcept -> std::optional<scheme_info> {
    if (!(steps.empty_path_as_slash || steps.remove_default_port) || !u.has_scheme()) {
        return std::nullopt;
    }
    return builtin_scheme(u.scheme());
}

template <class Uri>
auto scheme_entry(const Uri& u, const normalize_steps& steps, const scheme_table& table) noexcept
    -> std::optional<scheme_info> {
    if (!(steps.empty_path_as_slash || steps.remove_default_port) || !u.has_scheme()) {
        return std::nullopt;
    }
    return table.find(u.scheme());
}

/// The original text of each component that normalization may rewrite; empty when it is missing.
template <class Uri>
constexpr auto rewritten_texts(const Uri& u) noexcept -> std::array<std::string_view, rewritten_count> {
    return {u.scheme(), u.user(), u.password(), u.host(), u.path(), u.query(), u.fragment()};
}

constexpr auto rewritten_index(rewritten c) noexcept -> std::size_t { return static_cast<std::size_t>(c); }

template <class Uri>
constexpr auto plan_normalization(const Uri& u, const normalize_steps& steps,
    const std::optional<scheme_info>& entry) noexcept -> normalization_plan {
    normalization_plan plan{.steps = steps};
    const byte_rules percent{
        .decode_unreserved = steps.decode_unreserved, .uppercase_hex = steps.uppercase_percent_encoding};
    plan.rules.fill(percent);
    // A scheme has no '%', so only the case of its letters can change.
    plan.rules[rewritten_index(rewritten::scheme)] = byte_rules{.lowercase = steps.lowercase_scheme};
    plan.rules[rewritten_index(rewritten::host)].lowercase = steps.lowercase_host;

    if (const std::optional<ipv6_address> address = steps.canonical_ipv6 ? u.host_ipv6() : std::nullopt) {
        plan.canonical_host = true;
        plan.ipv6[0] = '[';
        char* const end = write_ipv6(address->to_bytes(), plan.ipv6.data() + 1);
        *end = ']';
        plan.ipv6_length = static_cast<std::size_t>(end + 1 - plan.ipv6.data());
        plan.host_canonicalized = plan.canonical_ipv6() != u.host();
    }

    const std::array<std::string_view, rewritten_count> texts = rewritten_texts(u);
    for (std::size_t i = 0; i < rewritten_count; ++i) {
        const bool canonical = plan.canonical_host && i == rewritten_index(rewritten::host);
        plan.changed[i] = !canonical && rewrites(texts[i], plan.rules[i]);
    }

    if (u.has_port()) {
        const result<std::optional<std::uint16_t>> number = u.port_number();
        const bool is_default = entry && entry->default_port && number && *number == entry->default_port;
        plan.removes_port = (steps.remove_empty_port && u.port().empty()) || (steps.remove_default_port && is_default);
    }
    const std::string_view path = u.path();
    plan.slashes_path =
        steps.empty_path_as_slash && u.has_authority() && path.empty() && entry && entry->empty_path_as_slash;
    plan.removes_dot_segments = steps.remove_dot_segments && path.starts_with('/') && has_dot_segments(path);
    return plan;
}

template <class Uri>
auto normalized_parts(const Uri& u, const normalization_plan& plan, std::string& storage) -> uri_parts {
    assert(!plan.changes_nothing());
    const std::array<std::string_view, rewritten_count> texts = rewritten_texts(u);
    constexpr std::size_t path_index = rewritten_index(rewritten::path);
    // A path that only loses dot segments is written too: they are removed where it is written.
    std::array<bool, rewritten_count> written = plan.changed;
    written[path_index] = written[path_index] || plan.removes_dot_segments;
    std::size_t size = 0;
    for (std::size_t i = 0; i < rewritten_count; ++i) {
        size += written[i] ? texts[i].size() : 0;
    }

    // Neither the rules nor removing dot segments make a component longer, so `size` bytes are enough.
    std::array<text_range, rewritten_count> ranges{};
    storage.resize_and_overwrite(
        size, [&texts, &plan, &written, &ranges](char* buffer, std::size_t) noexcept -> std::size_t {
            std::size_t at = 0;
            for (std::size_t i = 0; i < rewritten_count; ++i) {
                if (!written[i]) {
                    continue;
                }
                const std::size_t begin = at;
                for_each_normalized_byte(
                    texts[i], plan.rules[i], [buffer, &at](char c) noexcept -> void { buffer[at++] = c; });
                // Decoding first: "%2E" decoded is a dot segment.
                const std::string_view text{buffer + begin, at - begin};
                if (i == path_index && plan.steps.remove_dot_segments && text.starts_with('/') &&
                    has_dot_segments(text)) {
                    at = begin + remove_dot_segments_to(text, buffer + begin);
                }
                ranges[i] = text_range{.begin = begin, .end = at};
            }
            return at;
        });
    std::array<std::string_view, rewritten_count> results = texts;
    for (std::size_t i = 0; i < rewritten_count; ++i) {
        if (written[i]) {
            results[i] = slice(storage, ranges[i]);
        }
    }

    uri_parts parts = parts_of(u);
    const auto result_of = [&results](rewritten c) -> piece { return piece{results[rewritten_index(c)]}; };
    const auto is_written = [&written](rewritten c) -> bool { return written[rewritten_index(c)]; };
    if (is_written(rewritten::scheme)) {
        parts.scheme = result_of(rewritten::scheme);
    }
    if (is_written(rewritten::user)) {
        parts.user = result_of(rewritten::user);
    }
    if (is_written(rewritten::password)) {
        parts.password = result_of(rewritten::password);
    }
    if (plan.canonical_host) {
        parts.host = piece_list{piece{plan.canonical_ipv6()}};
    } else if (is_written(rewritten::host)) {
        parts.host = piece_list{result_of(rewritten::host)};
    }
    if (plan.removes_port) {
        parts.port.reset();
    }
    parts.path = piece_list{plan.slashes_path ? piece{std::string_view{"/"}} : result_of(rewritten::path)};
    if (is_written(rewritten::query)) {
        parts.query = piece_list{result_of(rewritten::query)};
    }
    if (is_written(rewritten::fragment)) {
        parts.fragment = result_of(rewritten::fragment);
    }
    return parts;
}

template <class Uri>
auto normalized_text(const Uri& u, const normalize_steps& steps, const std::optional<scheme_info>& entry)
    -> std::optional<std::string> {
    const normalization_plan plan = plan_normalization(u, steps, entry);
    if (plan.changes_nothing()) {
        return std::nullopt;
    }
    std::string storage;
    return concat(normalized_parts(u, plan, storage)).text;
}

template <class Uri> auto normalized_uri(const Uri& u, const normalization_plan& plan) -> result<uri> {
    if (plan.changes_nothing()) {
        if constexpr (std::same_as<Uri, uri>) {
            return u;
        } else {
            return uri{u};
        }
    }
    std::string storage;
    result<assembled> built = assemble(normalized_parts(u, plan, storage));
    if (!built) {
        return std::unexpected{built.error()};
    }
    return access::construct<uri>(std::move(built->text), built->offsets);
}

inline auto normalize_uri_in_place(uri& u, const normalization_plan& plan) -> result<void> {
    if (plan.changes_nothing()) {
        return {};
    }
    std::string storage;
    return access::rewrite(u, normalized_parts(u, plan, storage));
}

template <class Uri>
auto scheme_entry_in(const Uri& u, const normalize_steps& steps, const scheme_table* table) noexcept
    -> std::optional<scheme_info> {
    return table ? scheme_entry(u, steps, *table) : scheme_entry(u, steps);
}

template <class A, class B>
auto compare_normalized(const A& a, const B& b, const normalize_steps& steps, const scheme_table* table)
    -> std::weak_ordering {
    const std::optional<std::string> x = normalized_text(a, steps, scheme_entry_in(a, steps, table));
    const std::optional<std::string> y = normalized_text(b, steps, scheme_entry_in(b, steps, table));
    return (x ? std::string_view{*x} : a.text()) <=> (y ? std::string_view{*y} : b.text());
}

template <class A, class B>
auto equal_normalized(const A& a, const B& b, const normalize_steps& steps, const scheme_table* table) -> bool {
    const std::optional<std::string> x = normalized_text(a, steps, scheme_entry_in(a, steps, table));
    const std::optional<std::string> y = normalized_text(b, steps, scheme_entry_in(b, steps, table));
    return (x ? std::string_view{*x} : a.text()) == (y ? std::string_view{*y} : b.text());
}

template <class Uri>
auto hash_normalized(const Uri& u, const normalize_steps& steps, const scheme_table* table) -> std::size_t {
    const std::optional<std::string> text = normalized_text(u, steps, scheme_entry_in(u, steps, table));
    return std::hash<std::string_view>{}(text ? std::string_view{*text} : u.text());
}

} // namespace uripp::detail
