#pragma once

#include "uripp/uri.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <ranges>
#include <string_view>
#include <utility>

namespace uripp {

// NOLINTNEXTLINE(bugprone-exception-escape): rewritten in place, so nothing allocates; the substrings are in range
inline auto segments_ref::erase(iterator first, iterator last) noexcept -> iterator {
    if (!precedes(first, last)) {
        return last;
    }
    const std::string_view path = m_uri->path();
    const std::size_t from = offset_of(first);
    result<iterator> rewritten = end();
    if (first == begin() && last == end()) {
        rewritten = rewrite_at({detail::piece{path.substr(0, is_absolute() ? 1 : 0)}}, detail::no_position);
    } else if (last != end()) {
        rewritten =
            rewrite_at({detail::piece{path.substr(0, from)}, detail::piece{path.substr(offset_of(last))}}, from);
    } else {
        // The segments up to the last go, with the '/' before the first of them.
        rewritten = rewrite_at({detail::piece{path.substr(0, from - 1)}}, detail::no_position);
    }
    assert(rewritten.has_value());
    return rewritten.value_or(end());
}

inline auto segments_ref::pop_back() noexcept -> void {
    assert(!empty());
    if (empty()) {
        return;
    }
    iterator last = end();
    --last;
    erase(last, end());
}

inline auto segments_ref::current() const noexcept -> segments_view { return std::as_const(*m_uri).segments(); }

inline auto segments_ref::next(iterator pos) const noexcept -> iterator {
    assert(pos != end());
    return pos == end() ? pos : ++pos;
}

inline auto segments_ref::offset_of(iterator pos) const noexcept -> std::size_t {
    const std::string_view path = m_uri->path();
    if (pos == end()) {
        return path.size();
    }
    const std::string_view segment = *pos;
    const std::size_t offset = detail::offset_in(path, segment);
    assert(offset + segment.size() <= path.size());
    return offset;
}

inline auto segments_ref::precedes(iterator first, iterator last) const noexcept -> bool {
    if (first == last || first == end()) {
        assert(first == last);
        return false;
    }
    // An empty last segment starts where end() does, but comes before it.
    const bool before = last == end() || offset_of(first) < offset_of(last);
    assert(before);
    return before;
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

inline auto segments_ref::insert_piece(iterator pos, const detail::piece& segments) -> result<iterator> {
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(pos);
    if (pos != end()) {
        return rewrite_at(
            {detail::piece{path.substr(0, at)}, segments, detail::piece{"/"}, detail::piece{path.substr(at)}}, at);
    }
    if (empty()) {
        return rewrite_at({detail::piece{path}, segments}, path.size());
    }
    return rewrite_at({detail::piece{path}, detail::piece{"/"}, segments}, path.size() + 1);
}

inline auto segments_ref::replace_piece(iterator first, iterator last, const detail::piece& segments)
    -> result<iterator> {
    const std::string_view path = m_uri->path();
    const std::size_t at = offset_of(first);
    // The '/' before `last` stays; the last segment ends the path.
    const std::size_t end_of_replaced = last == end() ? path.size() : offset_of(last) - 1;
    return rewrite_at({detail::piece{path.substr(0, at)}, segments, detail::piece{path.substr(end_of_replaced)}}, at);
}

template <class Group, class Edit>
auto segments_ref::with_group(Group& group, bool decoded, const Edit& edit) -> result<iterator> {
    using element = detail::group_element_t<Group&>;
    const detail::group_generator<element> generator{
        std::ranges::data(group), static_cast<std::size_t>(std::ranges::size(group)), segment_chars, decoded, false};
    const result<detail::group_measure> measured =
        generator.measure(m_uri->text(), [decoded](std::string_view segment, detail::group_run) -> result<void> {
            return decoded ? result<void>{} : validate(segment, segment_chars);
        });
    if (!measured) {
        return std::unexpected{measured.error()};
    }
    return edit(detail::piece::generated(generator, measured->length, measured->independent), generator.count());
}

template <class Group> auto segments_ref::insert_group(iterator pos, Group& group, bool decoded) -> result<iterator> {
    return with_group(
        group, decoded, [this, pos](const detail::piece& segments, std::size_t count) -> result<iterator> {
            return count == 0 ? result<iterator>{pos} : insert_piece(pos, segments);
        });
}

template <class Group>
auto segments_ref::replace_group(iterator first, iterator last, Group& group, bool decoded) -> result<iterator> {
    return with_group(
        group, decoded, [this, first, last](const detail::piece& segments, std::size_t count) -> result<iterator> {
            if (!precedes(first, last)) {
                return count == 0 ? result<iterator>{last} : insert_piece(first, segments);
            }
            return count == 0 ? result<iterator>{erase(first, last)} : replace_piece(first, last, segments);
        });
}

template <class Group> auto segments_ref::assign_group(Group& group, bool decoded) -> result<void> {
    return with_group(group, decoded, [this](const detail::piece& segments, std::size_t count) -> result<iterator> {
        if (count == 0) {
            clear();
            return end();
        }
        const std::string_view path = m_uri->path();
        return rewrite_at({detail::piece{path.substr(0, is_absolute() ? 1 : 0)}, segments}, detail::no_position);
    }).transform([](const iterator&) -> void {});
}

inline auto segments_ref::rewrite_at(const detail::piece_list& path, std::size_t focus) -> result<iterator> {
    detail::piece_list new_path = path;
    // A relative path whose first segment became empty would start with '/' and read as absolute: "./" keeps it
    // relative. After an authority the path was empty, and a '/' in front makes the empty first segment.
    if (!is_absolute() && path.head().starts_with_slash) {
        const std::string_view front = m_uri->has_authority() ? "/" : "./";
        new_path = detail::piece_list{detail::piece{front}};
        new_path.append(path);
        if (focus != detail::no_position) {
            focus += front.size();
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
