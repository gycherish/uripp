#pragma once

#include "uripp/uri.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

namespace uripp {

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto params_ref::erase(iterator pos) noexcept -> iterator {
    assert(pos != end());
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    iterator next = pos;
    ++next;
    // A query left empty by erasing goes with its '?'.
    result<iterator> rewritten = end();
    if (next != end()) {
        const detail::piece_list new_query{
            detail::piece{query.substr(0, at)}, detail::piece{query.substr(offset_of(next))}};
        rewritten = rewrite_at(new_query.length() > 0 ? &new_query : nullptr, at);
    } else if (pos != begin()) {
        // The last parameter goes with the separator before it.
        const detail::piece_list new_query{detail::piece{query.substr(0, at - 1)}};
        rewritten = rewrite_at(new_query.length() > 0 ? &new_query : nullptr, detail::no_position);
    } else {
        rewritten = rewrite_at(nullptr, detail::no_position);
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

inline auto params_ref::clear() noexcept -> void { m_uri->remove_query(); }

inline auto params_ref::current() const noexcept -> params_view { return std::as_const(*m_uri).params(m_rules); }

inline auto params_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view query = m_uri->query();
    if (pos == end()) {
        return query.size();
    }
    return detail::offset_in(query, (*pos).text());
}

inline auto params_ref::param_at(std::size_t offset) const noexcept -> iterator {
    const params_view params = current();
    for (iterator it = params.begin(); it != params.end(); ++it) {
        if (offset_of(it) == offset) {
            return it;
        }
    }
    return params.end();
}

inline auto params_ref::original_value(std::optional<std::string_view> value) const noexcept
    -> result<std::optional<detail::piece>> {
    if (!value) {
        return std::optional<detail::piece>{};
    }
    const result<void> valid = validate(*value, value_chars());
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return detail::piece{*value};
}

inline auto params_ref::original_param(std::string_view key, std::optional<std::string_view> value) const noexcept
    -> result<detail::piece_list> {
    const result<void> valid = validate(key, key_chars());
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return original_value(value).transform([key](const std::optional<detail::piece>& piece) -> detail::piece_list {
        return param_pieces(detail::piece{key}, piece);
    });
}

inline auto params_ref::insert_param(iterator pos, const detail::piece_list& param) -> result<iterator> {
    const std::string_view query = m_uri->query();
    detail::piece_list new_query;
    if (pos != end()) {
        const std::size_t at = offset_of(pos);
        new_query.push_back(detail::piece{query.substr(0, at)});
        new_query.append(param);
        new_query.push_back(detail::piece{"&"});
        new_query.push_back(detail::piece{query.substr(at)});
        return rewrite_at(&new_query, at);
    }
    if (empty()) {
        return rewrite_at(&param, 0);
    }
    new_query.push_back(detail::piece{query});
    new_query.push_back(detail::piece{"&"});
    new_query.append(param);
    return rewrite_at(&new_query, query.size() + 1);
}

inline auto params_ref::replace_param(iterator pos, const detail::piece_list& param) -> result<iterator> {
    assert(pos != end());
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    detail::piece_list new_query{detail::piece{query.substr(0, at)}};
    new_query.append(param);
    new_query.push_back(detail::piece{query.substr(at + (*pos).text().size())});
    return rewrite_at(&new_query, at);
}

inline auto params_ref::set_param(std::string_view key, const std::optional<detail::piece>& value) -> result<iterator> {
    const iterator found = find(key);
    if (found == end()) {
        return insert_param(end(), param_pieces(encoded(key), value));
    }
    // The first match does not move: the parameters before it stay as they are.
    const std::size_t at = offset_of(found);
    const detail::piece_list new_value = value ? detail::piece_list{detail::piece{"="}, *value} : detail::piece_list{};
    const result<std::size_t> rewritten = m_uri->rewrite_params(key, &new_value, m_rules);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    return param_at(at);
}

inline auto params_ref::rewrite_at(const detail::piece_list* query, std::size_t focus) -> result<iterator> {
    const result<void> rewritten = m_uri->rewrite_query(query);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    return focus == detail::no_position ? end() : param_at(focus);
}

} // namespace uripp
