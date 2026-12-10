#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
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

/// The bytes [begin, end) of a text.
struct text_range {
    std::size_t begin{};
    std::size_t end{};

    friend constexpr auto operator==(const text_range& a, const text_range& b) noexcept -> bool = default;
};

/// Narrows a length or an offset to the 32 bits of an offset table. Above max_length it fails with `too_long`, which
/// the caller chooses by what the value is: input_too_long for the length of an input, result_too_long for that of a
/// result. It is the only place where the library narrows a length to std::uint32_t.
constexpr auto to_offset(std::size_t value, error too_long) noexcept -> result<std::uint32_t> {
    if (value > max_length) {
        return std::unexpected{too_long};
    }
    return static_cast<std::uint32_t>(value);
}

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
    [[nodiscard]] constexpr auto has(component c, std::size_t size) const noexcept -> bool {
        switch (c) {
        case component::scheme:
            return end_of(1) > 0;
        case component::authority:
        case component::host:
            return end_of(2) - end_of(1) >= 2;
        case component::userinfo:
        case component::user:
            return end_of(3) > end_of(2);
        case component::password:
            return end_of(3) - end_of(2) >= 2;
        case component::port:
            return end_of(5) > end_of(4);
        case component::path:
            return true;
        case component::query:
            return end_of(7) > end_of(6);
        case component::fragment:
            return size > end_of(7);
        }
        return false;
    }

    /// The bytes of the component in the text of `size` bytes that this table was parsed from, without its
    /// delimiters. A missing component gets the empty range at the start of its part.
    [[nodiscard]] constexpr auto range(component c, std::size_t size) const noexcept -> text_range {
        const bool exists = has(c, size);
        switch (c) {
        case component::scheme:
            return exists ? text_range{.begin = 0, .end = end_of(1) - 1} : text_range{};
        case component::authority:
            return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(5)} : empty_at(end_of(1));
        case component::userinfo:
            return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(3) - 1} : empty_at(end_of(2));
        case component::user:
            return exists ? text_range{.begin = end_of(1) + 2, .end = end_of(2)} : empty_at(end_of(2));
        case component::password:
            return exists ? text_range{.begin = end_of(2) + 1, .end = end_of(3) - 1} : empty_at(end_of(2));
        case component::host:
            return text_range{.begin = end_of(3), .end = end_of(4)};
        case component::port:
            return exists ? text_range{.begin = end_of(4) + 1, .end = end_of(5)} : empty_at(end_of(4));
        case component::path:
            return text_range{.begin = end_of(5), .end = end_of(6)};
        case component::query:
            return exists ? text_range{.begin = end_of(6) + 1, .end = end_of(7)} : empty_at(end_of(6));
        case component::fragment:
            return exists ? text_range{.begin = end_of(7) + 1, .end = size} : empty_at(end_of(7));
        }
        return text_range{};
    }

    /// The component in `text`, which must be the text that this table was parsed from; empty when it is missing.
    [[nodiscard]] constexpr auto slice(component c, std::string_view text) const noexcept -> std::string_view {
        const text_range r = range(c, text.size());
        return std::string_view{text.data() + r.begin, r.end - r.begin};
    }

    /// The kind of the host; host_kind::none exactly when there is no authority.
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
