#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/uri_base.hpp"

#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <string_view>

namespace uripp {

/// A URI reference parsed from text of the caller's, which it refers to without copying: the text must outlive the
/// view. The text is the input of the parse byte for byte, so it parses back into the same components. A view other
/// than the empty one comes from uripp::parse or a URI literal.
class uri_view : public uri_base {
public:
    /// The empty relative reference.
    constexpr uri_view() noexcept = default;

    /// The text that was parsed.
    [[nodiscard]] constexpr auto text() const noexcept -> std::string_view { return m_text; }

    /// Whether the texts are equal byte for byte.
    friend constexpr auto operator==(const uri_view& a, const uri_view& b) noexcept -> bool {
        return a.m_text == b.m_text;
    }

    /// The order of the texts, byte by byte as unsigned values.
    friend constexpr auto operator<=>(const uri_view& a, const uri_view& b) noexcept -> std::strong_ordering {
        return a.m_text <=> b.m_text;
    }

private:
    friend struct detail::access;

    /// The view of `text`, whose offset table, made by detail::parse_offsets, is `offsets`. It checks nothing.
    constexpr uri_view(std::string_view text, const detail::offset_table& offsets) noexcept
        : uri_base{offsets}, m_text{text} {}

    std::string_view m_text{};
};

} // namespace uripp

/// Formats the whole text of a URI view or value, not its display text, with the format specification of a string:
/// fill, alignment, width and precision.
// The constraint limits the specialization to types derived from uri_base, which are program-defined, as
// [namespace.std] requires; the check does not look at the constraint of a partial specialization.
// NOLINTBEGIN(bugprone-std-namespace-modification)
template <class Uri>
requires std::derived_from<Uri, uripp::uri_base>
struct std::formatter<Uri, char> : std::formatter<std::string_view, char> {
    template <class FormatContext>
    auto format(const Uri& uri, FormatContext& ctx) const -> typename FormatContext::iterator {
        return std::formatter<std::string_view, char>::format(uri.text(), ctx);
    }
};
// NOLINTEND(bugprone-std-namespace-modification)

/// The hash of the text: views of the same text hash alike, and a URI value hashes as its view.
template <> struct std::hash<uripp::uri_view> {
    auto operator()(const uripp::uri_view& uri) const noexcept -> std::size_t {
        return std::hash<std::string_view>{}(uri.text());
    }
};
