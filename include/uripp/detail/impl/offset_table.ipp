#pragma once

#include "uripp/detail/offset_table.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>

namespace uripp::detail {

constexpr auto to_offset(std::size_t value, error too_long) noexcept -> result<std::uint32_t> {
    if (value > max_length) {
        return std::unexpected{too_long};
    }
    return static_cast<std::uint32_t>(value);
}

constexpr auto offset_table::has(component c, std::size_t size) const noexcept -> bool {
    switch (c) {
    case component::scheme:
        return end_of(1) > 0;
    case component::authority:
    case component::host:
        return end_of(2) - end_of(1) >= 2;
    case component::userinfo:
    case component::user:
        return end_of(3) > end_of(2);
    case component::password:
        return end_of(3) - end_of(2) >= 2;
    case component::port:
        return end_of(5) > end_of(4);
    case component::path:
        return true;
    case component::query:
        return end_of(7) > end_of(6);
    case component::fragment:
        return size > end_of(7);
    }
    return false;
}

constexpr auto offset_table::range(component c, std::size_t size) const noexcept -> text_range {
    const bool exists = has(c, size);
    switch (c) {
    case component::scheme:
        return exists ? text_range{.begin = 0, .end = end_of(1) - 1} : text_range{};
    case component::authority:
        return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(5)} : empty_at(end_of(1));
    case component::userinfo:
        return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(3) - 1} : empty_at(end_of(2));
    case component::user:
        return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(2)} : empty_at(end_of(2));
    case component::password:
        return exists ? text_range{.begin = end_of(2) + 1, .end = end_of(3) - 1} : empty_at(end_of(2));
    case component::host:
        return text_range{.begin = end_of(3), .end = end_of(4)};
    case component::port:
        return exists ? text_range{.begin = end_of(4) + 1, .end = end_of(5)} : empty_at(end_of(4));
    case component::path:
        return text_range{.begin = end_of(5), .end = end_of(6)};
    case component::query:
        return exists ? text_range{.begin = end_of(6) + 1, .end = end_of(7)} : empty_at(end_of(6));
    case component::fragment:
        return exists ? text_range{.begin = end_of(7) + 1, .end = size} : empty_at(end_of(7));
    }
    return text_range{};
}

} // namespace uripp::detail
