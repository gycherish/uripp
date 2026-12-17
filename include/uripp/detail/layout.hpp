#pragma once

#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace uripp::detail {

/// The components of a URI reference to assemble. Each piece must write text of the syntax of its component: text
/// pieces are validated, encoded pieces are made so by their character set, and generated pieces by the first pass
/// of their proxy. Without an authority, user, password and port are missing and the host writes nothing; with a
/// password there is a user.
struct uri_parts {
    std::optional<piece> scheme{};
    bool has_authority{};
    /// There is a userinfo exactly when there is a user.
    std::optional<piece> user{};
    std::optional<piece> password{};
    /// An IP literal set from address text is three pieces, '[', the text and ']', so that the text is not copied.
    piece_seq host{};
    std::optional<piece> port{};
    /// Without the prefix that the assembly adds.
    piece_seq path{};
    std::optional<piece_seq> query{};
    std::optional<piece> fragment{};
};

/// The components of a URI object, as text pieces that refer to its text; its path includes any prefix it has.
template <class Uri> constexpr auto parts_of(const Uri& uri) noexcept -> uri_parts;

/// Indexed by extent_index().
using component_extents = std::array<std::optional<text_range>, component_count>;

constexpr auto extent_index(component c) noexcept -> std::size_t { return static_cast<std::size_t>(c); }

/// Where `offsets`, the table of a text of `size` bytes, puts each component that exists.
constexpr auto extents_of(const offset_table& offsets, std::size_t size) noexcept -> component_extents;

/// The delimiters that an assembly writes between components, as pieces that a layout refers to.
inline constexpr piece colon_piece{std::string_view{":"}};
inline constexpr piece double_slash_piece{std::string_view{"//"}};
inline constexpr piece at_sign_piece{std::string_view{"@"}};
inline constexpr piece question_mark_piece{std::string_view{"?"}};
inline constexpr piece number_sign_piece{std::string_view{"#"}};

/// Each text that legality_prefix gives, as a piece.
inline constexpr std::array<piece, 4> prefix_pieces{piece{std::string_view{}}, piece{std::string_view{"/"}},
    piece{std::string_view{"/."}}, piece{std::string_view{"./"}}};

/// The piece of prefix_pieces whose text is `prefix`, a result of legality_prefix.
constexpr auto prefix_piece(std::string_view prefix) noexcept -> const piece&;

struct layout_item {
    const piece* content{};
    std::size_t at{};
};

/// Where the pieces of an assembled text go, and where its components are, worked out before any byte is written.
/// Empty pieces are left out.
class layout {
public:
    /// 13 single items, and the pieces of the host, the path and the query.
    static constexpr std::size_t capacity = 13 + (3 * piece_list::capacity);

    /// It refers to the pieces of `parts`, which must outlive it.
    constexpr explicit layout(const uri_parts& parts) noexcept;

    explicit layout(const uri_parts&& parts) = delete;

    /// The largest std::size_t when the length does not fit one, and then the positions mean nothing.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t { return m_length; }

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    [[nodiscard]] constexpr auto operator[](std::size_t k) const noexcept -> const layout_item& { return m_items[k]; }

    [[nodiscard]] constexpr auto extents() const noexcept -> const component_extents& { return m_extents; }

    /// Writes the text at `out`, which has length() writable bytes that do not overlap the source of any piece.
    auto write(char* out) const noexcept -> void;

private:
    constexpr auto add(const piece& p) noexcept -> text_range;

    constexpr auto add(const piece_seq& pieces) noexcept -> text_range;

    constexpr auto mark(component c, const text_range& range) noexcept -> void { m_extents[extent_index(c)] = range; }

    std::array<layout_item, capacity> m_items{};
    std::size_t m_count{};
    std::size_t m_length{};
    component_extents m_extents{};
};

} // namespace uripp::detail

#include "uripp/detail/impl/layout.ipp"
