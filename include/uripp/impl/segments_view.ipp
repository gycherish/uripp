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

constexpr auto segments_view::iterator::end_of_segment(std::string_view path, std::size_t begin) noexcept
    -> std::size_t {
    if (begin > path.size()) {
        return begin;
    }
    const std::size_t slash = path.find('/', begin);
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
        return std::string_view{m_path.data() + m_path.size(), 0};
    }
    return *it;
}

} // namespace uripp
