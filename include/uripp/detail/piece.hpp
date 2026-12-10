#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <string_view>

namespace uripp::detail {

constexpr auto saturating_add(std::size_t a, std::size_t b) noexcept -> std::size_t {
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    return b > largest - a ? largest : a + b;
}

/// A part of an assembled text: text written as it is, or bytes written percent-encoded. It refers to its source,
/// which must stay valid while it is used.
class piece {
public:
    constexpr piece() noexcept = default;

    constexpr explicit piece(std::string_view text) noexcept : m_source{text}, m_length{text.size()} {}

    [[nodiscard]] static constexpr auto encoded(
        std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept -> piece;

    /// The largest std::size_t when the length does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t { return m_length; }

    [[nodiscard]] constexpr auto is_encoded() const noexcept -> bool { return m_encoded; }

    /// The text, or the bytes to encode.
    [[nodiscard]] constexpr auto source() const noexcept -> std::string_view { return m_source; }

    /// Writes it at `out`, which has length() writable bytes that do not overlap the source, and returns the end.
    auto write(char* out) const noexcept -> char*;

    /// Gives the bytes it writes to `scanner`, from the left, until the scanner is done.
    constexpr auto scan(path_head_scanner& scanner) const noexcept -> void;

private:
    std::string_view m_source{};
    std::size_t m_length{};
    charset m_allowed{};
    bool m_encoded{};
    bool m_space_as_plus{};
};

/// Fixed capacity, so that it never allocates.
class piece_list {
public:
    static constexpr std::size_t capacity = 8;

    constexpr piece_list() noexcept = default;

    constexpr piece_list(std::initializer_list<piece> list) noexcept {
        for (const piece& p : list) {
            push_back(p);
        }
    }

    /// Precondition: count() < capacity, checked by assert; without it, the piece is dropped.
    constexpr auto push_back(const piece& p) noexcept -> void;

    /// Under the precondition of push_back for each piece of `other`.
    constexpr auto append(const piece_list& other) noexcept -> void {
        for (const piece& p : other) {
            push_back(p);
        }
    }

    [[nodiscard]] constexpr auto begin() const noexcept -> const piece* { return m_items.data(); }

    [[nodiscard]] constexpr auto end() const noexcept -> const piece* { return m_items.data() + m_count; }

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    /// The largest std::size_t when the length does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t;

    /// The head of the path they write, as path_head_of gives it, found without writing the path.
    [[nodiscard]] constexpr auto head() const noexcept -> path_head;

    /// Writes them at `out`, which has length() writable bytes that do not overlap their sources, and returns the end.
    auto write(char* out) const noexcept -> char*;

private:
    std::array<piece, capacity> m_items{};
    std::size_t m_count{};
};

} // namespace uripp::detail

#include "uripp/detail/impl/piece.ipp"
