#pragma once

#include "uripp/detail/layout.hpp"

#include <cassert>
#include <cstddef>

namespace uripp::detail {

template <class Uri> constexpr auto parts_of(const Uri& uri) noexcept -> uri_parts {
    uri_parts parts{.has_authority = uri.has_authority(), .host = {piece{uri.host()}}, .path = {piece{uri.path()}}};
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
        parts.query = piece_list{piece{uri.query()}};
    }
    if (uri.has_fragment()) {
        parts.fragment = piece{uri.fragment()};
    }
    return parts;
}

constexpr auto extents_of(const offset_table& offsets, std::size_t size) noexcept -> component_extents {
    component_extents extents{};
    for (std::size_t i = 0; i < component_count; ++i) {
        const auto c = static_cast<component>(i);
        if (offsets.has(c, size)) {
            extents[i] = offsets.range(c, size);
        }
    }
    return extents;
}

constexpr layout::layout(const uri_parts& parts) noexcept {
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
    add(parts.path);
    mark(component::path, text_range{.begin = path_begin, .end = m_length});
    if (parts.query) {
        add(piece{"?"});
        mark(component::query, add(*parts.query));
    }
    if (parts.fragment) {
        add(piece{"#"});
        mark(component::fragment, add(*parts.fragment));
    }
}

inline auto layout::write(char* out) const noexcept -> void {
    for (std::size_t k = 0; k < m_count; ++k) {
        m_items[k].content.write(out + m_items[k].at);
    }
}

constexpr auto layout::add(const piece& p) noexcept -> text_range {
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

constexpr auto layout::add(const piece_list& list) noexcept -> text_range {
    const std::size_t begin = m_length;
    for (const piece& p : list) {
        add(p);
    }
    return text_range{.begin = begin, .end = m_length};
}

} // namespace uripp::detail
