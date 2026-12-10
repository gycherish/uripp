#pragma once

#include "uripp/params_view.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <string_view>
#include <vector>

namespace uripp {

constexpr auto params_view::iterator::operator++() noexcept -> iterator& {
    m_begin = m_end + 1;
    find_end();
    return *this;
}

constexpr auto params_view::iterator::operator++(int) noexcept -> iterator {
    const iterator old = *this;
    ++*this;
    return old;
}

constexpr auto params_view::iterator::find_end() noexcept -> void {
    const std::size_t n = m_query.size();
    if (m_begin > n) {
        m_end = m_begin;
        m_key_end = m_begin;
        return;
    }
    const char* const p = m_query.data();
    std::size_t key_end = std::string_view::npos;
    std::size_t i = m_begin;
    for (; i < n; ++i) {
        const char c = p[i];
        if (detail::is_param_separator(c, m_semicolon)) {
            break;
        }
        if (c == '=' && key_end == std::string_view::npos) {
            key_end = i;
        }
    }
    m_end = i;
    m_key_end = key_end == std::string_view::npos ? i : key_end;
}

constexpr auto params_view::size() const noexcept -> std::size_t {
    if (empty()) {
        return 0;
    }
    std::size_t count = 1;
    for (const char c : m_query) {
        if (detail::is_param_separator(c, m_rules.semicolon_separator)) {
            ++count;
        }
    }
    return count;
}

constexpr auto params_view::operator[](std::size_t i) const noexcept -> param_view {
    const iterator last = end();
    iterator it = begin();
    for (std::size_t k = 0; k < i && it != last; ++k) {
        ++it;
    }
    assert(it != last);
    if (it == last) {
        return detail::access::construct<param_view>(
            std::string_view{m_query.data() + m_query.size(), 0}, std::size_t{0}, m_rules.plus_as_space);
    }
    return *it;
}

constexpr auto params_view::find(std::string_view key) const noexcept -> iterator {
    const iterator last = end();
    for (iterator it = begin(); it != last; ++it) {
        if (detail::param_key_equals(it->key(), key, m_rules)) {
            return it;
        }
    }
    return last;
}

inline auto params_view::to_vector() const -> result<std::vector<param_view>> {
    const iterator last = end();
    std::size_t count = 0;
    for (iterator it = begin(); it != last; ++it) {
        if (count == m_rules.max_params) {
            return std::unexpected{uripp::error::too_many_params};
        }
        ++count;
    }
    std::vector<param_view> params;
    params.reserve(count);
    for (iterator it = begin(); it != last; ++it) {
        params.push_back(*it);
    }
    return params;
}

} // namespace uripp
