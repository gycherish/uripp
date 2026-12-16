#pragma once

#include "uripp/segments_view.hpp"

#include <cassert>
#include <cstddef>
#include <string_view>

namespace uripp {

constexpr auto segments_view::iterator::operator++() noexcept -> iterator& {
    m_begin = m_end + 1;
    m_end = end_of_segment(m_path, m_begin);
    return *this;
}

constexpr auto segments_view::iterator::operator++(int) noexcept -> iterator {
    const iterator old = *this;
    ++*this;
    return old;
}

constexpr auto segments_view::iterator::operator--() noexcept -> iterator& {
    const std::size_t n = m_path.size();
    const std::size_t first = m_path.starts_with('/') ? 1 : 0;
    // At end() of a path without segments, end() is begin() too.
    const bool at_begin = m_begin > n ? n == first : m_begin <= first;
    assert(!at_begin);
    if (at_begin) {
        return *this;
    }
    const std::size_t end = m_begin > n ? n : m_begin - 1;
    // The '/' of an absolute path is found too, so the first segment starts after it.
    const char* const p = m_path.data();
    std::size_t begin = end;
    while (begin > 0 && p[begin - 1] != '/') {
        --begin;
    }
    m_begin = begin;
    m_end = end;
    return *this;
}

constexpr auto segments_view::iterator::operator--(int) noexcept -> iterator {
    const iterator old = *this;
    --*this;
    return old;
}

constexpr auto segments_view::iterator::end_of_segment(std::string_view path, std::size_t begin) noexcept
    -> std::size_t {
    if (begin > path.size()) {
        return begin;
    }
    const std::size_t slash = detail::find_char(path, '/', begin);
    return slash == std::string_view::npos ? path.size() : slash;
}

constexpr auto segments_view::size() const noexcept -> std::size_t {
    if (empty()) {
        return 0;
    }
    std::size_t count = 1;
    for (std::size_t i = first_segment(); i < m_path.size(); ++i) {
        if (m_path[i] == '/') {
            ++count;
        }
    }
    return count;
}

constexpr auto segments_view::operator[](std::size_t i) const noexcept -> std::string_view {
    const iterator last = end();
    iterator it = begin();
    for (std::size_t k = 0; k < i && it != last; ++k) {
        ++it;
    }
    assert(it != last);
    if (it == last) {
        return empty_at_end();
    }
    return *it;
}

constexpr auto segments_view::front() const noexcept -> std::string_view {
    assert(!empty());
    if (empty()) {
        return empty_at_end();
    }
    return *begin();
}

constexpr auto segments_view::back() const noexcept -> std::string_view {
    assert(!empty());
    if (empty()) {
        return empty_at_end();
    }
    iterator last = end();
    --last;
    return *last;
}

} // namespace uripp
