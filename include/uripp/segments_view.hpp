#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/arrow_proxy.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/percent.hpp"

#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>

namespace uripp {

class segments_view;

} // namespace uripp

// Declared before the view is defined, so that no use inside its definition sees the primary templates.
// The view refers to the URI text, so its iterators stay valid after the view is gone.
template <> inline constexpr bool std::ranges::enable_borrowed_range<uripp::segments_view> = true;
// The view is cheap to copy and does not own the text.
template <> inline constexpr bool std::ranges::enable_view<uripp::segments_view> = true;

namespace uripp {

/// The segments of a path (RFC 3986 section 3.3): without the one leading '/' of an absolute path, the rest split at
/// every '/'; an empty rest has no segments, and empty segments count. "/a/b/" has the segments "a", "b" and "".
/// Each segment is its original form, a part of the path text whose data() points into the path, even when it is
/// empty. The view and its iterators refer to the URI text, not to the view, and are valid while the text is.
/// Only the library makes a view of a path, which it has validated: segments() of a URI gives one.
class segments_view {
public:
    class iterator {
    public:
        using value_type = std::string_view;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::bidirectional_iterator_tag;
        /// The elements are values, not references, so only an input iterator in the C++17 sense: std::prev and a
        /// negative std::advance need not work, while --it and std::ranges::prev do.
        using iterator_category = std::input_iterator_tag;

        constexpr iterator() noexcept = default;

        [[nodiscard]] constexpr auto operator*() const noexcept -> std::string_view {
            return std::string_view{m_path.data() + m_begin, m_end - m_begin};
        }

        [[nodiscard]] constexpr auto operator->() const noexcept -> detail::arrow_proxy<std::string_view> {
            return {**this};
        }

        constexpr auto operator++() noexcept -> iterator&;

        constexpr auto operator++(int) noexcept -> iterator;

        /// Steps to the previous segment, scanning left from the '/' before this one, or from the end of the path at
        /// end(), to the '/' before that; it takes time linear in the size of that segment. Precondition: the
        /// iterator is not begin(), checked by assert; without it, the iterator stays as it is.
        constexpr auto operator--() noexcept -> iterator&;

        constexpr auto operator--(int) noexcept -> iterator;

        friend constexpr auto operator==(const iterator& a, const iterator& b) noexcept -> bool {
            return a.m_begin == b.m_begin;
        }

    private:
        friend class segments_view;

        /// The segment that starts at `begin`; the end iterator when `begin` is past the end of the path.
        constexpr iterator(std::string_view path, std::size_t begin) noexcept
            : m_path{path}, m_begin{begin}, m_end{end_of_segment(path, begin)} {}

        [[nodiscard]] static constexpr auto end_of_segment(std::string_view path, std::size_t begin) noexcept
            -> std::size_t;

        std::string_view m_path{};
        /// The start of the segment; the size of the path plus one at the end.
        std::size_t m_begin{};
        std::size_t m_end{};
    };

    /// The view of the empty path.
    constexpr segments_view() noexcept = default;

    /// Whether the path starts with '/'.
    [[nodiscard]] constexpr auto is_absolute() const noexcept -> bool { return m_path.starts_with('/'); }

    [[nodiscard]] constexpr auto begin() const noexcept -> iterator {
        const std::size_t start = first_segment();
        return start == m_path.size() ? end() : iterator{m_path, start};
    }

    [[nodiscard]] constexpr auto end() const noexcept -> iterator { return iterator{m_path, m_path.size() + 1}; }

    /// Whether there are no segments: the path is "" or "/".
    [[nodiscard]] constexpr auto empty() const noexcept -> bool { return first_segment() == m_path.size(); }

    /// The number of segments, counted anew on each call.
    [[nodiscard]] constexpr auto size() const noexcept -> std::size_t;

    /// Segment `i`, found by a linear scan. Precondition: i < size(), checked by assert; without it, the result is
    /// the empty segment at the end of the path.
    [[nodiscard]] constexpr auto operator[](std::size_t i) const noexcept -> std::string_view;

    /// The first segment, in time linear in its size. Precondition: !empty(), checked by assert; without it, the
    /// result is the empty segment at the end of the path.
    [[nodiscard]] constexpr auto front() const noexcept -> std::string_view;

    /// The last segment, found by scanning left from the end of the path, in time linear in its size. "/a/b/" ends
    /// with an empty segment. Precondition: !empty(), checked by assert; without it, the result is the empty segment
    /// at the end of the path.
    [[nodiscard]] constexpr auto back() const noexcept -> std::string_view;

    /// A lazy bidirectional range of the decoded segments, one new std::string for each segment, so decoded().back()
    /// is the decoded last segment. A decoded segment may contain '/', from "%2F".
    [[nodiscard]] auto decoded() const {
        return std::views::transform(
            *this, [](std::string_view segment) -> std::string { return detail::decode_valid(segment, false); });
    }

private:
    friend struct detail::access;
    friend class segments_ref;

    /// The view of a path the library has validated.
    constexpr explicit segments_view(std::string_view path) noexcept : m_path{path} {}

    [[nodiscard]] constexpr auto first_segment() const noexcept -> std::size_t { return is_absolute() ? 1 : 0; }

    /// The segment that starts `offset` bytes into the path; end() when none does.
    [[nodiscard]] constexpr auto segment_at(std::size_t offset) const noexcept -> iterator {
        const std::size_t first = first_segment();
        const bool starts_segment =
            !empty() && offset <= m_path.size() && (offset == first || (offset > first && m_path[offset - 1] == '/'));
        return starts_segment ? iterator{m_path, offset} : end();
    }

    /// What a precondition violation reads: nothing, at the end of the path.
    [[nodiscard]] constexpr auto empty_at_end() const noexcept -> std::string_view {
        return std::string_view{m_path.data() + m_path.size(), 0};
    }

    std::string_view m_path{};
};

} // namespace uripp

#include "uripp/impl/segments_view.ipp"
