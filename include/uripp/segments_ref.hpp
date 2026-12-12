#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/segments_view.hpp"

#include <cstddef>
#include <initializer_list>
#include <string_view>

namespace uripp {

class uri;

/// The segments of the path of a URI value, to read and to edit; segments() of a non-const uri gives one. It refers
/// to the value, which must outlive it, and holds nothing else: every operation reads the path as it is then. Any
/// change to the value, through the proxy or not, invalidates the iterators taken before it; an edit returns an
/// iterator into the new path. Reading is as segments_view reads.
///
/// An edit that would leave a single empty segment leaves no segment, as a path cannot hold just one empty segment:
/// it returns end(). A path is kept relative or absolute by its edits: a relative path whose first segment becomes
/// empty gets the segment "." in front without an authority, as "a//b" without its first segment becomes ".//b",
/// and a '/' after one, as "http://h" given the segments "" and "x" becomes "http://h//x". Erasing a "." that the
/// library put in front of the path, here or as the prefix that keeps a path legal, puts it back, so a loop that
/// erases the first segment until none is left may not end: clear() erases them all.
class segments_ref {
public:
    using iterator = segments_view::iterator;

    [[nodiscard]] auto begin() const noexcept -> iterator { return current().begin(); }

    [[nodiscard]] auto end() const noexcept -> iterator { return current().end(); }

    /// @copydoc segments_view::empty()
    [[nodiscard]] auto empty() const noexcept -> bool { return current().empty(); }

    /// @copydoc segments_view::size()
    [[nodiscard]] auto size() const noexcept -> std::size_t { return current().size(); }

    /// @copydoc segments_view::operator[]
    [[nodiscard]] auto operator[](std::size_t i) const noexcept -> std::string_view { return current()[i]; }

    /// @copydoc segments_view::front()
    [[nodiscard]] auto front() const noexcept -> std::string_view { return current().front(); }

    /// @copydoc segments_view::back()
    [[nodiscard]] auto back() const noexcept -> std::string_view { return current().back(); }

    /// Whether the path starts with '/'; uri::set_path_absolute changes it.
    [[nodiscard]] auto is_absolute() const noexcept -> bool { return current().is_absolute(); }

    /// A lazy bidirectional range of the decoded segments, valid until the value changes.
    [[nodiscard]] auto decoded() const { return current().decoded(); }

    /// @name Editing
    /// Each `pos`, `first` and `last` must be an iterator of the path as it is now, end() included, checked by assert;
    /// `first` must not come after `last`, also checked by assert, and without it the range counts as empty. An
    /// original form must be pchar and valid "%XX": a '/' is invalid_character. A decoded form is encoded with
    /// segment_chars, so '/' and '%' are encoded. "." and ".." are written as they are, in either form, and act as dot
    /// segments when a reference is resolved or normalized. On failure the value is unchanged.
    ///
    /// A group is a std::initializer_list, or a range in contiguous storage of known size, such as a std::vector, a
    /// std::array or a std::span, whose elements are std::string_view, std::basic_string<char> of any allocator,
    /// const char* or char*; other ranges do not compile: copy them into a std::vector first. A pointer must not be
    /// null and must point to a NUL-terminated text. The group is assembled once, and its elements are read twice, so
    /// they must not change during the call. When an element shares bytes with the value's text, the edit writes into
    /// a new buffer, which allocates once.
    ///@{

    /// Inserts a segment before `pos`; returns the iterator to it.
    [[nodiscard]] auto insert(iterator pos, std::string_view segment) -> result<iterator> {
        return original_piece(segment).and_then(
            [this, pos](const detail::piece& piece) -> result<iterator> { return insert_piece(pos, piece); });
    }

    /// Inserts the segments of `group` before `pos`; returns the iterator to the first of them, or `pos` when the
    /// group is empty.
    [[nodiscard]] auto insert(iterator pos, std::initializer_list<std::string_view> group) -> result<iterator> {
        return insert_group(pos, group, false);
    }

    template <detail::segment_group R> [[nodiscard]] auto insert(iterator pos, R&& group) -> result<iterator> {
        return insert_group(pos, group, false);
    }

    [[nodiscard]] auto insert_decoded(iterator pos, std::string_view segment) -> result<iterator> {
        return insert_piece(pos, encoded_piece(segment));
    }

    [[nodiscard]] auto insert_decoded(iterator pos, std::initializer_list<std::string_view> group) -> result<iterator> {
        return insert_group(pos, group, true);
    }

    template <detail::segment_group R> [[nodiscard]] auto insert_decoded(iterator pos, R&& group) -> result<iterator> {
        return insert_group(pos, group, true);
    }

    /// Replaces the segment at `pos`, which is not end(); returns the iterator to it.
    [[nodiscard]] auto replace(iterator pos, std::string_view segment) -> result<iterator> {
        return original_piece(segment).and_then([this, pos](const detail::piece& piece) -> result<iterator> {
            return replace_piece(pos, next(pos), piece);
        });
    }

    /// Replaces the segments [first, last) with those of `group`; returns the iterator to the first new segment. An
    /// empty group erases them, as erase(first, last) does. When `first` is `last`, an empty group changes nothing
    /// and gives `last`, and another is inserted before `first`.
    [[nodiscard]] auto replace(iterator first, iterator last, std::initializer_list<std::string_view> group)
        -> result<iterator> {
        return replace_group(first, last, group, false);
    }

    template <detail::segment_group R>
    [[nodiscard]] auto replace(iterator first, iterator last, R&& group) -> result<iterator> {
        return replace_group(first, last, group, false);
    }

    [[nodiscard]] auto replace_decoded(iterator pos, std::string_view segment) -> result<iterator> {
        return replace_piece(pos, next(pos), encoded_piece(segment));
    }

    [[nodiscard]] auto replace_decoded(iterator first, iterator last, std::initializer_list<std::string_view> group)
        -> result<iterator> {
        return replace_group(first, last, group, true);
    }

    template <detail::segment_group R>
    [[nodiscard]] auto replace_decoded(iterator first, iterator last, R&& group) -> result<iterator> {
        return replace_group(first, last, group, true);
    }

    /// Replaces every segment with those of `group`, keeping the path absolute or relative; an empty group is
    /// clear().
    [[nodiscard]] auto assign(std::initializer_list<std::string_view> group) -> result<void> {
        return assign_group(group, false);
    }

    template <detail::segment_group R> [[nodiscard]] auto assign(R&& group) -> result<void> {
        return assign_group(group, false);
    }

    [[nodiscard]] auto assign_decoded(std::initializer_list<std::string_view> group) -> result<void> {
        return assign_group(group, true);
    }

    template <detail::segment_group R> [[nodiscard]] auto assign_decoded(R&& group) -> result<void> {
        return assign_group(group, true);
    }

    [[nodiscard]] auto push_back(std::string_view segment) -> result<void> {
        return insert(end(), segment).transform([](const iterator&) -> void {});
    }

    [[nodiscard]] auto push_back_decoded(std::string_view segment) -> result<void> {
        return insert_decoded(end(), segment).transform([](const iterator&) -> void {});
    }

    /// Erases the segment at `pos`, which is not end(); returns the iterator to the segment that followed it. It never
    /// fails and never allocates.
    auto erase(iterator pos) noexcept -> iterator { return erase(pos, next(pos)); }

    /// Erases the segments [first, last); returns the iterator to the segment that followed them, which is `last`
    /// when the range is empty.
    auto erase(iterator first, iterator last) noexcept -> iterator;

    /// Erases the last segment, in time linear in its size. Precondition: !empty(), checked by assert.
    auto pop_back() noexcept -> void;

    /// Erases every segment and keeps the path absolute or relative: "/a/b" becomes "/", "a/b" becomes "".
    auto clear() noexcept -> void {
        if (empty()) {
            return;
        }
        erase(begin(), end());
    }

    ///@}

private:
    friend struct detail::access;

    explicit segments_ref(uri& owner) noexcept : m_uri{&owner} {}

    [[nodiscard]] auto current() const noexcept -> segments_view;

    /// Precondition: `pos` is not end(), checked by assert.
    [[nodiscard]] auto next(iterator pos) const noexcept -> iterator;

    /// Where the segment at `pos` starts in the path; the size of the path for end().
    [[nodiscard]] auto offset_of(iterator pos) const noexcept -> std::size_t;

    /// Whether `first` comes before `last`, which it must not follow, checked by assert.
    [[nodiscard]] auto precedes(iterator first, iterator last) const noexcept -> bool;

    /// The segment that starts `offset` bytes into the path; end() when none does.
    [[nodiscard]] auto segment_at(std::size_t offset) const noexcept -> iterator;

    [[nodiscard]] static auto original_piece(std::string_view segment) noexcept -> result<detail::piece>;

    [[nodiscard]] static auto encoded_piece(std::string_view segment) noexcept -> detail::piece {
        return detail::piece::encoded(segment, segment_chars, false);
    }

    /// Inserts the segments that `segments` writes, one or more, before `pos`.
    [[nodiscard]] auto insert_piece(iterator pos, const detail::piece& segments) -> result<iterator>;

    /// Replaces the segments [first, last), of which there is at least one.
    [[nodiscard]] auto replace_piece(iterator first, iterator last, const detail::piece& segments) -> result<iterator>;

    /// Gives edit(piece, count) the generated piece of `group` and the number of its elements; the error of its first
    /// invalid original form, when not `decoded`.
    template <class Group, class Edit>
    [[nodiscard]] auto with_group(Group& group, bool decoded, const Edit& edit) -> result<iterator>;

    template <class Group>
    [[nodiscard]] auto insert_group(iterator pos, Group& group, bool decoded) -> result<iterator>;

    template <class Group>
    [[nodiscard]] auto replace_group(iterator first, iterator last, Group& group, bool decoded) -> result<iterator>;

    template <class Group> [[nodiscard]] auto assign_group(Group& group, bool decoded) -> result<void>;

    /// Rewrites the path to `path`, and returns the segment that starts `focus` bytes into it, which moves with what is
    /// put in front of a relative path that would start with '/' and with the prefix the assembly adds; end() for
    /// detail::no_position.
    [[nodiscard]] auto rewrite_at(const detail::piece_list& path, std::size_t focus) -> result<iterator>;

    uri* m_uri{};
};

} // namespace uripp

// The definitions are included at the end of uri.hpp, because of the circular dependency.
#include "uripp/uri.hpp"
