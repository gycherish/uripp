#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace uripp::detail {

enum class component : std::uint8_t {
    scheme,
    authority,
    userinfo,
    user,
    password,
    host,
    port,
    path,
    query,
    fragment,
};

inline constexpr std::size_t component_count = 10;

/// Fails with `too_long` above max_length. It is the library's only narrowing to std::uint32_t.
constexpr auto to_offset(std::size_t value, error too_long) noexcept -> result<std::uint32_t>;

/// Where the components of a parsed text are, and the kind of its host.
///
/// The text is 8 consecutive parts, each possibly empty: P1 `scheme ":"`; P2 `"//" user`, or `"//"` when there is
/// no userinfo; P3 `":" password "@"`, or `"@"` when the userinfo has no ':'; P4 the host, brackets included;
/// P5 `":" port`; P6 the path; P7 `"?" query`; P8 `"#" fragment`. The table holds the ends of P1 to P7; P8 ends
/// at the end of the text. A component exists exactly when its part is not empty, so an empty component and a
/// missing one differ. The default table is that of the empty text; any other comes from parse_offsets, through
/// the private constructor that `access` opens to it.
class offset_table {
public:
    constexpr offset_table() noexcept = default;

    /// Whether the component exists in the text of `size` bytes that this table was parsed from. The path always
    /// exists; the host exists exactly when the authority does.
    [[nodiscard]] constexpr auto has(component c, std::size_t size) const noexcept -> bool;

    /// The bytes of the component in the text of `size` bytes that this table was parsed from, without its
    /// delimiters. A missing component gets the empty range at the start of its part.
    [[nodiscard]] constexpr auto range(component c, std::size_t size) const noexcept -> text_range;

    /// The component in `text`, which must be the text that this table was parsed from; empty when it is missing.
    [[nodiscard]] constexpr auto slice(component c, std::string_view text) const noexcept -> std::string_view {
        return detail::slice(text, range(c, text.size()));
    }

    /// host_kind::none exactly when there is no authority.
    [[nodiscard]] constexpr auto host_kind() const noexcept -> uripp::host_kind { return m_host_kind; }

    friend constexpr auto operator==(const offset_table& a, const offset_table& b) noexcept -> bool = default;

private:
    friend struct access;

    constexpr offset_table(const std::array<std::uint32_t, 7>& ends, uripp::host_kind kind) noexcept
        : m_ends{ends}, m_host_kind{kind} {}

    /// The end of part P1 to P7.
    [[nodiscard]] constexpr auto end_of(std::size_t part) const noexcept -> std::size_t { return m_ends[part - 1]; }

    [[nodiscard]] static constexpr auto empty_at(std::size_t pos) noexcept -> text_range {
        return text_range{.begin = pos, .end = pos};
    }

    std::array<std::uint32_t, 7> m_ends{};
    uripp::host_kind m_host_kind{uripp::host_kind::none};
};

} // namespace uripp::detail

#include "uripp/detail/impl/offset_table.ipp"
