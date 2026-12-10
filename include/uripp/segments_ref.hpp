#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/segments_view.hpp"

#include <cstddef>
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
/// empty gets the segment "." in front, as "a//b" without its first segment becomes ".//b". Erasing a "." that the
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

    /// Whether the path starts with '/'; uri::set_path_absolute changes it.
    [[nodiscard]] auto is_absolute() const noexcept -> bool { return current().is_absolute(); }

    /// A lazy forward range of the decoded segments, valid until the value changes.
    [[nodiscard]] auto decoded() const { return current().decoded(); }

    /// @name Editing
    /// Each `pos`, `first` and `last` must be an iterator of the path as it is now, end() included, checked by assert.
    /// An original form must be pchar and valid "%XX": a '/' is invalid_character. A decoded form is encoded with
    /// segment_chars, so '/' and '%' are encoded; "." and ".." are written as they are. On failure the value is
    /// unchanged.
    ///@{

    /// Inserts a segment before `pos`; returns the iterator to it.
    [[nodiscard]] auto insert(iterator pos, std::string_view segment) -> result<iterator> {
        return original_piece(segment).and_then(
            [this, pos](const detail::piece& piece) -> result<iterator> { return insert_piece(pos, piece); });
    }

    [[nodiscard]] auto insert_decoded(iterator pos, std::string_view segment) -> result<iterator> {
        return insert_piece(pos, encoded_piece(segment));
    }

    /// Replaces the segment at `pos`, which is not end(); returns the iterator to it.
    [[nodiscard]] auto replace(iterator pos, std::string_view segment) -> result<iterator> {
        return original_piece(segment).and_then(
            [this, pos](const detail::piece& piece) -> result<iterator> { return replace_piece(pos, piece); });
    }

    [[nodiscard]] auto replace_decoded(iterator pos, std::string_view segment) -> result<iterator> {
        return replace_piece(pos, encoded_piece(segment));
    }

    [[nodiscard]] auto push_back(std::string_view segment) -> result<void> {
        return insert(end(), segment).transform([](const iterator&) -> void {});
    }

    [[nodiscard]] auto push_back_decoded(std::string_view segment) -> result<void> {
        return insert_decoded(end(), segment).transform([](const iterator&) -> void {});
    }

    /// Erases the segment at `pos`, which is not end(); returns the iterator to the segment that followed it. It never
    /// fails and never allocates.
    auto erase(iterator pos) noexcept -> iterator;

    /// Erases the segments [first, last); returns the iterator to the segment that followed them.
    auto erase(iterator first, iterator last) noexcept -> iterator;

    /// Erases the last segment. Precondition: !empty(), checked by assert.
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

    /// Where the segment at `pos` starts in the path.
    [[nodiscard]] auto offset_of(iterator pos) const noexcept -> std::size_t;

    /// The segment that starts `offset` bytes into the path; end() when none does.
    [[nodiscard]] auto segment_at(std::size_t offset) const noexcept -> iterator;

    [[nodiscard]] static auto original_piece(std::string_view segment) noexcept -> result<detail::piece>;

    [[nodiscard]] static auto encoded_piece(std::string_view segment) noexcept -> detail::piece {
        return detail::piece::encoded(segment, segment_chars, false);
    }

    [[nodiscard]] auto insert_piece(iterator pos, const detail::piece& segment) -> result<iterator>;

    [[nodiscard]] auto replace_piece(iterator pos, const detail::piece& segment) -> result<iterator>;

    /// Rewrites the path to `path`, and returns the segment that starts `focus` bytes into it, which moves with the
    /// "./" put in front and the prefix the assembly adds; end() for detail::no_position.
    [[nodiscard]] auto rewrite_at(const detail::piece_list& path, std::size_t focus) -> result<iterator>;

    uri* m_uri{};
};

} // namespace uripp

// The definitions are included at the end of uri.hpp, because of the circular dependency.
#include "uripp/uri.hpp"
