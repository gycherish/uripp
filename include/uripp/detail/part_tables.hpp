#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace uripp::detail {

/// Where the path and the query of an origin-form (RFC 9112 section 3.2.1), `absolute-path [ "?" query ]`, are: the
/// table holds the end of the path. Its has, range and slice mean what those of offset_table mean, for any component:
/// only the path and the query can exist; a missing component gets the empty range at 0 when it comes before the path
/// in a URI, and at the end of the text when it comes after. The default table is that of the empty text, which is no
/// origin-form; any other comes from parse_origin_form_table, through the private constructor that `access` opens to
/// it.
class origin_form_table {
public:
    constexpr origin_form_table() noexcept = default;

    /// Whether the component exists in the text of `size` bytes that this table was parsed from.
    [[nodiscard]] constexpr auto has(component c, std::size_t size) const noexcept -> bool;

    /// The bytes of the component in the text of `size` bytes that this table was parsed from, without its delimiter.
    [[nodiscard]] constexpr auto range(component c, std::size_t size) const noexcept -> text_range;

    /// The component in `text`, which must be the text that this table was parsed from; empty when it is missing.
    [[nodiscard]] constexpr auto slice(component c, std::string_view text) const noexcept -> std::string_view {
        return detail::slice(text, range(c, text.size()));
    }

    friend constexpr auto operator==(const origin_form_table& a, const origin_form_table& b) noexcept -> bool = default;

private:
    friend struct access;

    constexpr explicit origin_form_table(std::uint32_t path_end) noexcept : m_path_end{path_end} {}

    /// The '?' that starts the query, or the end of the text.
    std::uint32_t m_path_end{};
};

/// Where the components of an authority (RFC 3986 section 3.2), `[ userinfo "@" ] host [ ":" port ]`, are, and the
/// kind of its host. The text splits as an offset table splits an authority, without the leading "//": the user, then
/// `":" password "@"` or `"@"`, the host, and `":" port` to the end of the text. Its has, range and slice mean what
/// those of offset_table mean, for any component: the authority and the host always exist; a missing component gets
/// the empty range at 0 when it comes before the authority in a URI, at the end of the text when it comes after, and
/// at the start of its part inside it. The default table is that of the empty text: an empty host name. Any other
/// comes from parse_authority_table, through the private constructor that `access` opens to it.
class authority_table {
public:
    constexpr authority_table() noexcept = default;

    /// Whether the component exists in the text of `size` bytes that this table was parsed from.
    [[nodiscard]] constexpr auto has(component c, std::size_t size) const noexcept -> bool;

    /// The bytes of the component in the text of `size` bytes that this table was parsed from, without its
    /// delimiters.
    [[nodiscard]] constexpr auto range(component c, std::size_t size) const noexcept -> text_range;

    /// The component in `text`, which must be the text that this table was parsed from; empty when it is missing.
    [[nodiscard]] constexpr auto slice(component c, std::string_view text) const noexcept -> std::string_view {
        return detail::slice(text, range(c, text.size()));
    }

    /// Never host_kind::none: an authority always has a host.
    [[nodiscard]] constexpr auto host_kind() const noexcept -> uripp::host_kind { return m_host_kind; }

    friend constexpr auto operator==(const authority_table& a, const authority_table& b) noexcept -> bool = default;

private:
    friend struct access;

    constexpr authority_table(
        std::uint32_t user_end, std::uint32_t host_begin, std::uint32_t host_end, uripp::host_kind kind) noexcept
        : m_user_end{user_end}, m_host_begin{host_begin}, m_host_end{host_end}, m_host_kind{kind} {}

    [[nodiscard]] static constexpr auto empty_at(std::size_t pos) noexcept -> text_range {
        return text_range{.begin = pos, .end = pos};
    }

    /// The ':' of the userinfo, or its '@'; 0 without a userinfo.
    std::uint32_t m_user_end{};
    /// After the '@'; 0 without a userinfo.
    std::uint32_t m_host_begin{};
    /// The ':' before the port, or the end of the text.
    std::uint32_t m_host_end{};
    uripp::host_kind m_host_kind{uripp::host_kind::name};
};

} // namespace uripp::detail

#include "uripp/detail/impl/part_tables.ipp"
