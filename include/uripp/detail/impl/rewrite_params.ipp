#pragma once

#include "uripp/detail/rewrite_params.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <string>
#include <string_view>

namespace uripp::detail {

inline auto find_key_matches(std::string_view query, const query_rules& rules, std::string_view key) noexcept
    -> key_match_scan {
    key_match_scan scan;
    for (const param_view p : access::construct<params_view>(query, rules)) {
        if (param_key_equals(p.key(), key, rules)) {
            const std::size_t begin = offset_in(query, p.text());
            if (scan.count == 0) {
                scan.first = begin;
            }
            scan.last = begin;
            scan.last_key_size = p.key().size();
            ++scan.count;
        }
    }
    return scan;
}

template <class OnSeparator, class OnParam>
auto walk_kept_params(std::string_view query, const query_rules& rules, const key_match_scan& scan, bool keep_first,
    OnSeparator on_separator, OnParam on_param) noexcept -> std::size_t {
    assert(scan.count > 0);
    const std::string_view last_key{query.data() + scan.last, scan.last_key_size};
    std::size_t kept = 0;
    char separator = '\0';
    for (const param_view p : access::construct<params_view>(query, rules)) {
        const std::size_t begin = offset_in(query, p.text());
        const bool first_match = begin == scan.first;
        const bool match = first_match || begin == scan.last ||
            (scan.first < begin && begin < scan.last && param_keys_equal(p.key(), last_key, rules));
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

inline auto compact_params(char* buffer, const text_range& query, const query_rules& rules, const key_match_scan& scan,
    bool keep_first) noexcept -> compacted_params {
    compacted_params compacted{.end = query.begin};
    walk_kept_params(
        std::string_view{buffer + query.begin, query.end - query.begin}, rules, scan, keep_first,
        [&](char c) -> void { buffer[compacted.end++] = c; },
        [&](std::size_t begin, const param_view& p, bool first_match) -> void {
            if (first_match) {
                compacted.first_value =
                    text_range{.begin = compacted.end + p.key().size(), .end = compacted.end + p.text().size()};
            }
            std::memmove(buffer + compacted.end, buffer + query.begin + begin, p.text().size());
            compacted.end += p.text().size();
        });
    return compacted;
}

inline auto rewrite_params(std::string& text, const offset_table& offsets, const query_rules& rules,
    std::string_view key, const piece_list* value) -> result<params_rewritten> {
    const std::size_t size = text.size();
    if (!offsets.has(component::query, size)) {
        return params_rewritten{.offsets = offsets, .erased = 0};
    }
    const text_range query = offsets.range(component::query, size);
    const std::string_view old_query = slice(text, query);
    const key_match_scan scan = find_key_matches(old_query, rules, key);
    if (scan.count == 0) {
        return params_rewritten{.offsets = offsets, .erased = 0};
    }
    const bool keep_first = value != nullptr;
    const std::size_t value_length = keep_first ? value->length() : 0;

    std::size_t query_length = 0;
    const std::size_t kept = walk_kept_params(
        old_query, rules, scan, keep_first, [&](char) -> void { ++query_length; },
        [&](std::size_t, const param_view& p, bool first_match) -> void {
            query_length = saturating_add(
                query_length, first_match ? saturating_add(p.key().size(), value_length) : p.text().size());
        });
    const std::size_t fragment_size = size - query.end;
    // Removing that leaves the query empty removes it with its '?'; setting keeps the parameter it sets.
    const bool query_removed = kept == 0 || (!keep_first && query_length == 0);
    const std::size_t query_end = query_removed ? query.begin - 1 : saturating_add(query.begin, query_length);
    const std::size_t new_size = saturating_add(query_end, fragment_size);
    if (const result<std::uint32_t> fits = to_offset(new_size, error::result_too_long); !fits) {
        return std::unexpected{fits.error()};
    }

    component_extents extents = extents_of(offsets, size);
    if (query_removed) {
        extents[extent_index(component::query)].reset();
    } else {
        extents[extent_index(component::query)] = text_range{.begin = query.begin, .end = query_end};
    }
    if (fragment_size > 0) {
        extents[extent_index(component::fragment)] = text_range{.begin = query_end + 1, .end = new_size};
    }
    const std::size_t erased = keep_first ? scan.count - 1 : scan.count;
    const auto with_erased = [erased](const offset_table& new_offsets) -> params_rewritten {
        return params_rewritten{.offsets = new_offsets, .erased = erased};
    };

    // Removing never lengthens the text, so it is always done in place.
    bool in_place = !keep_first || new_size <= text.capacity();
    if (keep_first) {
        for (const piece& p : *value) {
            in_place = in_place && !overlaps(p.source(), text);
        }
    }
    if (in_place) {
        text.resize_and_overwrite(std::max(size, new_size), [&](char* buffer, std::size_t) noexcept -> std::size_t {
            const compacted_params compacted = compact_params(buffer, query, rules, scan, keep_first);
            const std::size_t fragment_at = query_removed ? query.begin - 1 : compacted.end;
            std::memmove(buffer + fragment_at, buffer + query.end, fragment_size);
            if (keep_first) {
                // The first match does not move: what follows its value moves once, then the value is written.
                const text_range old_value = compacted.first_value;
                std::memmove(buffer + old_value.begin + value_length, buffer + old_value.end,
                    fragment_at + fragment_size - old_value.end);
                value->write(buffer + old_value.begin);
            }
            return new_size;
        });
        return reparse_in_place(text, extents).transform(with_erased);
    }

    return rewrite_in_new_buffer(text, new_size, extents, [&](char* buffer) noexcept -> void {
        std::memcpy(buffer, text.data(), query.begin);
        char* out = buffer + query.begin;
        walk_kept_params(
            old_query, rules, scan, true, [&out](char c) -> void { *out++ = c; },
            [&out, value](std::size_t, const param_view& p, bool first_match) -> void {
                const std::string_view kept_text = first_match ? p.key() : p.text();
                std::memcpy(out, kept_text.data(), kept_text.size());
                out += kept_text.size();
                if (first_match) {
                    out = value->write(out);
                }
            });
        std::memcpy(out, text.data() + query.end, fragment_size);
    }).transform(with_erased);
}

} // namespace uripp::detail
