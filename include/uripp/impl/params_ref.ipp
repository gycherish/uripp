#pragma once

#include "uripp/uri.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>

namespace uripp {

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto params_ref::unset(iterator pos) noexcept -> iterator {
    assert(pos != end());
    if (pos == end() || !pos->has_value()) {
        return pos;
    }
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    const detail::piece_list new_query{
        detail::piece{query.substr(0, at + pos->key().size())}, detail::piece{query.substr(at + pos->text().size())}};
    const result<iterator> rewritten = rewrite_at(&new_query, at);
    assert(rewritten.has_value());
    return rewritten.value_or(end());
}

inline auto params_ref::set(iterator pos, std::string_view value) -> result<iterator> {
    const result<void> valid = validate(value, value_chars());
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return set_value(pos, detail::piece{value});
}

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto params_ref::erase(iterator first, iterator last) noexcept -> iterator {
    if (!precedes(first, last)) {
        return last;
    }
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(first);
    // A query left empty by erasing goes with its '?'.
    result<iterator> rewritten = end();
    if (last != end()) {
        const detail::piece_list new_query{
            detail::piece{query.substr(0, at)}, detail::piece{query.substr(offset_of(last))}};
        rewritten = rewrite_at(new_query.length() > 0 ? &new_query : nullptr, at);
    } else if (first != begin()) {
        // The last parameters go with the separator before the first of them.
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

inline auto params_ref::next(iterator pos) const noexcept -> iterator {
    assert(pos != end());
    return pos == end() ? pos : ++pos;
}

inline auto params_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view query = m_uri->query();
    if (pos == end()) {
        return query.size();
    }
    const std::string_view param = pos->text();
    const std::size_t offset = detail::offset_in(query, param);
    assert(offset + param.size() <= query.size());
    return offset;
}

inline auto params_ref::precedes(iterator first, iterator last) const noexcept -> bool {
    if (first == last || first == end()) {
        assert(first == last);
        return false;
    }
    // An empty last parameter starts where end() does, but comes before it.
    const bool before = last == end() || offset_of(first) < offset_of(last);
    assert(before);
    return before;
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

inline auto params_ref::insert_param(iterator pos, const detail::piece_list& params) -> result<iterator> {
    const std::string_view query = m_uri->query();
    detail::piece_list new_query;
    if (pos != end()) {
        const std::size_t at = offset_of(pos);
        new_query.push_back(detail::piece{query.substr(0, at)});
        new_query.append(params);
        new_query.push_back(detail::piece{"&"});
        new_query.push_back(detail::piece{query.substr(at)});
        return rewrite_at(&new_query, at);
    }
    if (empty()) {
        return rewrite_at(&params, 0);
    }
    new_query.push_back(detail::piece{query});
    new_query.push_back(detail::piece{"&"});
    new_query.append(params);
    return rewrite_at(&new_query, query.size() + 1);
}

inline auto params_ref::replace_params(iterator first, iterator last, const detail::piece_list& params)
    -> result<iterator> {
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(first);
    // The separator before `last` stays; the last parameter ends the query.
    const std::size_t end_of_replaced = last == end() ? query.size() : offset_of(last) - 1;
    detail::piece_list new_query{detail::piece{query.substr(0, at)}};
    new_query.append(params);
    new_query.push_back(detail::piece{query.substr(end_of_replaced)});
    return rewrite_at(&new_query, at);
}

inline auto params_ref::set_value(iterator pos, const detail::piece& value) -> result<iterator> {
    assert(pos != end());
    const std::string_view query = m_uri->query();
    const std::size_t at = offset_of(pos);
    const detail::piece_list new_query{detail::piece{query.substr(0, at + pos->key().size())}, detail::piece{"="},
        value, detail::piece{query.substr(at + pos->text().size())}};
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

template <class Group, class Edit>
auto params_ref::with_group(Group& group, bool decoded, const Edit& edit) -> result<iterator> {
    using element = detail::group_element_t<Group&>;
    const detail::group_generator<element> generator{std::ranges::data(group),
        static_cast<std::size_t>(std::ranges::size(group)), encode_chars(), decoded, m_rules.plus_as_space};
    const charset key = key_chars();
    const charset value = value_chars();
    const result<detail::group_measure> measured = generator.measure(
        m_uri->text(), [decoded, &key, &value](std::string_view bytes, detail::group_run kind) -> result<void> {
            if (decoded) {
                return {};
            }
            return validate(bytes, kind == detail::group_run::key ? key : value);
        });
    if (!measured) {
        return std::unexpected{measured.error()};
    }
    return edit(detail::piece::generated(generator, measured->length, measured->independent), generator.count());
}

template <class Group> auto params_ref::insert_group(iterator pos, Group& group, bool decoded) -> result<iterator> {
    return with_group(group, decoded, [this, pos](const detail::piece& params, std::size_t count) -> result<iterator> {
        return count == 0 ? result<iterator>{pos} : insert_param(pos, {params});
    });
}

template <class Group>
auto params_ref::replace_group(iterator first, iterator last, Group& group, bool decoded) -> result<iterator> {
    return with_group(
        group, decoded, [this, first, last](const detail::piece& params, std::size_t count) -> result<iterator> {
            if (!precedes(first, last)) {
                return count == 0 ? result<iterator>{last} : insert_param(first, {params});
            }
            return count == 0 ? result<iterator>{erase(first, last)} : replace_params(first, last, {params});
        });
}

template <class Group> auto params_ref::assign_group(Group& group, bool decoded) -> result<void> {
    return with_group(group, decoded, [this](const detail::piece& params, std::size_t count) -> result<iterator> {
        if (count == 0) {
            clear();
            return end();
        }
        const detail::piece_list new_query{params};
        return rewrite_at(&new_query, detail::no_position);
    }).transform([](const iterator&) -> void {});
}

inline auto params_ref::rewrite_at(const detail::piece_list* query, std::size_t focus) -> result<iterator> {
    const result<void> rewritten = m_uri->rewrite_query(query);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    return focus == detail::no_position ? end() : param_at(focus);
}

} // namespace uripp
