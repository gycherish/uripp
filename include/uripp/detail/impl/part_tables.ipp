#pragma once

#include "uripp/detail/part_tables.hpp"

#include <cstddef>

namespace uripp::detail {

constexpr auto origin_form_table::has(component c, std::size_t size) const noexcept -> bool {
    switch (c) {
    case component::scheme:
    case component::authority:
    case component::userinfo:
    case component::user:
    case component::password:
    case component::host:
    case component::port:
    case component::fragment:
        return false;
    case component::path:
        return true;
    case component::query:
        return m_path_end < size;
    }
    return false;
}

constexpr auto origin_form_table::range(component c, std::size_t size) const noexcept -> text_range {
    switch (c) {
    case component::scheme:
    case component::authority:
    case component::userinfo:
    case component::user:
    case component::password:
    case component::host:
    case component::port:
        return text_range{};
    case component::path:
        return text_range{.begin = 0, .end = m_path_end};
    case component::query:
        return has(c, size) ? text_range{.begin = std::size_t{m_path_end} + 1, .end = size}
                            : text_range{.begin = m_path_end, .end = m_path_end};
    case component::fragment:
        return text_range{.begin = size, .end = size};
    }
    return text_range{};
}

constexpr auto authority_table::has(component c, std::size_t size) const noexcept -> bool {
    switch (c) {
    case component::scheme:
    case component::path:
    case component::query:
    case component::fragment:
        return false;
    case component::authority:
    case component::host:
        return true;
    case component::userinfo:
    case component::user:
        return m_host_begin > m_user_end;
    case component::password:
        return m_host_begin - m_user_end >= 2;
    case component::port:
        return size > m_host_end;
    }
    return false;
}

constexpr auto authority_table::range(component c, std::size_t size) const noexcept -> text_range {
    const bool exists = has(c, size);
    switch (c) {
    case component::scheme:
        return text_range{};
    case component::authority:
        return text_range{.begin = 0, .end = size};
    case component::userinfo:
        return exists ? text_range{.begin = 0, .end = std::size_t{m_host_begin} - 1} : empty_at(m_user_end);
    case component::user:
        return exists ? text_range{.begin = 0, .end = m_user_end} : empty_at(m_user_end);
    case component::password:
        return exists ? text_range{.begin = std::size_t{m_user_end} + 1, .end = std::size_t{m_host_begin} - 1}
                      : empty_at(m_user_end);
    case component::host:
        return text_range{.begin = m_host_begin, .end = m_host_end};
    case component::port:
        return exists ? text_range{.begin = std::size_t{m_host_end} + 1, .end = size} : empty_at(m_host_end);
    case component::path:
    case component::query:
    case component::fragment:
        return empty_at(size);
    }
    return text_range{};
}

} // namespace uripp::detail
