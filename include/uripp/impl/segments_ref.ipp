#pragma once

#include "uripp/uri.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <string_view>
#include <utility>

namespace uripp {

inline auto segments_ref::erase(iterator pos) noexcept -> iterator {
    assert(pos != end());
    iterator next = pos;
    ++next;
    return erase(pos, next);
}

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto segments_ref::erase(iterator first, iterator last) noexcept -> iterator {
    if (first == last) {
        return last;
    }
    const std::string_view path = m_uri->path();
    const std::size_t from = offset_of(first);
    const std::size_t to = offset_of(last);
    const bool to_end = last == end();
    result<iterator> rewritten = end();
    if (first == begin() && to_end) {
        rewritten = rewrite_at({detail::piece{path.substr(0, is_absolute() ? 1 : 0)}}, detail::no_position);
    } else if (!to_end) {
        rewritten = rewrite_at({detail::piece{path.substr(0, from)}, detail::piece{path.substr(to)}}, from);
    } else {
        // The segments up to the last go, with the '/' before the first of them.
        rewritten = rewrite_at({detail::piece{path.substr(0, from - 1)}}, detail::no_position);
    }
    assert(rewritten.has_value());
    return rewritten.value_or(end());
}

inline auto segments_ref::pop_back() noexcept -> void {
    assert(!empty());
    iterator last = begin();
    for (iterator it = last; it != end(); ++it) {
        last = it;
    }
    erase(last, end());
}

inline auto segments_ref::current() const noexcept -> segments_view { return std::as_const(*m_uri).segments(); }

inline auto segments_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view path = m_uri->path();
    if (pos == current().end()) {
        return path.size();
    }
    return detail::offset_in(path, *pos);
}

inline auto segments_ref::segment_at(std::size_t offset) const noexcept -> iterator {
    const segments_view segments = current();
    for (iterator it = segments.begin(); it != segments.end(); ++it) {
        if (offset_of(it) == offset) {
            return it;
        }
    }
    return segments.end();
}

inline auto segments_ref::original_piece(std::string_view segment) noexcept -> result<detail::piece> {
    const result<void> valid = validate(segment, segment_chars);
    if (!valid) {
        return std::unexpected{valid.error()};
    }
    return detail::piece{segment};
}

inline auto segments_ref::insert_piece(iterator pos, const detail::piece& segment) -> result<iterator> {
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(pos);
    if (pos != end()) {
        return rewrite_at(
            {detail::piece{path.substr(0, at)}, segment, detail::piece{"/"}, detail::piece{path.substr(at)}}, at);
    }
    if (empty()) {
        return rewrite_at({detail::piece{path}, segment}, path.size());
    }
    return rewrite_at({detail::piece{path}, detail::piece{"/"}, segment}, path.size() + 1);
}

inline auto segments_ref::replace_piece(iterator pos, const detail::piece& segment) -> result<iterator> {
    assert(pos != end());
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(pos);
    return rewrite_at({detail::piece{path.substr(0, at)}, segment, detail::piece{path.substr(at + (*pos).size())}}, at);
}

inline auto segments_ref::rewrite_at(const detail::piece_list& path, std::size_t focus) -> result<iterator> {
    detail::piece_list new_path = path;
    // A relative path whose first segment became empty would start with '/' and read as absolute: "./" keeps it
    // relative.
    if (!is_absolute() && path.head().starts_with_slash) {
        new_path = detail::piece_list{detail::piece{"./"}};
        new_path.append(path);
        if (focus != detail::no_position) {
            focus += 2;
        }
    }
    const std::size_t length = new_path.length();
    const result<void> rewritten = m_uri->rewrite_path(new_path);
    if (!rewritten) {
        return std::unexpected{rewritten.error()};
    }
    if (focus == detail::no_position) {
        return end();
    }
    // The assembly adds a prefix in front of the path, and nothing else.
    return segment_at(focus + (m_uri->path().size() - length));
}

} // namespace uripp
