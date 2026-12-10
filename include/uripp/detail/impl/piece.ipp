#pragma once

#include "uripp/detail/piece.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <string_view>

namespace uripp::detail {

constexpr auto piece::encoded(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept -> piece {
    piece p{bytes};
    p.m_length = encoded_length(bytes, allowed, space_as_plus);
    p.m_allowed = allowed;
    p.m_encoded = true;
    p.m_space_as_plus = space_as_plus;
    return p;
}

inline auto piece::write(char* out) const noexcept -> char* {
    if (m_encoded) {
        return encode_into(out, m_source, m_allowed, m_space_as_plus);
    }
    if (!m_source.empty()) {
        std::memcpy(out, m_source.data(), m_source.size());
    }
    return out + m_source.size();
}

constexpr auto piece::scan(path_head_scanner& scanner) const noexcept -> void {
    if (!m_encoded) {
        scanner.add(m_source);
        return;
    }
    for (std::size_t i = 0; i < m_source.size() && !scanner.done(); ++i) {
        std::array<char, 3> bytes{};
        const char* const end =
            encode_into(bytes.data(), std::string_view{m_source.data() + i, 1}, m_allowed, m_space_as_plus);
        scanner.add(std::string_view{bytes.data(), end});
    }
}

constexpr auto piece_list::push_back(const piece& p) noexcept -> void {
    assert(m_count < capacity);
    if (m_count < capacity) {
        m_items[m_count++] = p;
    }
}

constexpr auto piece_list::length() const noexcept -> std::size_t {
    std::size_t total = 0;
    for (const piece& p : *this) {
        total = saturating_add(total, p.length());
    }
    return total;
}

constexpr auto piece_list::head() const noexcept -> path_head {
    path_head_scanner scanner;
    for (const piece& p : *this) {
        if (scanner.done()) {
            break;
        }
        p.scan(scanner);
    }
    return scanner.head();
}

inline auto piece_list::write(char* out) const noexcept -> char* {
    for (const piece& p : *this) {
        out = p.write(out);
    }
    return out;
}

} // namespace uripp::detail
