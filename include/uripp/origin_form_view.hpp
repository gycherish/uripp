#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/component_reading.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/params_view.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"

#include <string>
#include <string_view>

namespace uripp {

/// An HTTP request target in origin-form (RFC 9112 section 3.2.1), `absolute-path [ "?" query ]`, parsed from text of
/// the caller's, which it refers to without copying: the text must outlive the view. It has a path and maybe a query,
/// nothing else: a path that starts with "//" is still a path, so "//evil.com/x" has no host, and its segments are
/// "", "evil.com" and "x".
///
/// It is no URI view and does not convert to one, since parsed as a URI reference that text would have the authority
/// "evil.com". It has no comparison, hash, stream operator or formatter: use text() for those. Every std::string_view
/// and view that an accessor returns refers to the caller's text, not to this view. A view other than the default one
/// comes from parse_origin_form.
class origin_form_view {
public:
    /// The view of the empty text: an empty path and no query. It comes from no parse, since an origin-form starts
    /// with '/'.
    constexpr origin_form_view() noexcept = default;

    /// The whole text, the input of the parse byte for byte.
    [[nodiscard]] constexpr auto text() const noexcept -> std::string_view { return m_text; }

    /// Whether there is a '?': "/a?" has an empty query, "/a" has none.
    [[nodiscard]] constexpr auto has_query() const noexcept -> bool {
        return m_table.has(detail::component::query, m_text.size());
    }

    /// @name Original forms
    /// The part of the text, neither copied nor changed, without delimiters.
    ///@{

    /// It starts with '/', and may start with "//"; it is empty only in a default-constructed view.
    [[nodiscard]] constexpr auto path() const noexcept -> std::string_view {
        return m_table.slice(detail::component::path, m_text);
    }

    /// Empty when there is no query.
    [[nodiscard]] constexpr auto query() const noexcept -> std::string_view {
        return m_table.slice(detail::component::query, m_text);
    }

    ///@}

    /// @name Decoded forms
    /// Each "%XX" decoded to one byte; '+' and every other byte unchanged. Each is a new string. They never fail:
    /// parsing has checked every '%'. Not to allocate, give the original form to uripp::decode with a buffer, or
    /// compare it with uripp::decoded_equals or uripp::decoded_iequals.
    ///@{

    /// A decoded '/' cannot be told from one that was "%2F"; to tell them apart, decode segment by segment with
    /// segments().decoded().
    [[nodiscard]] auto decoded_path() const -> std::string { return detail::decode_component(path()); }

    /// A decoded '&' cannot be told from one that was "%26"; to tell them apart, decode parameter by parameter with
    /// params(). Empty when there is no query.
    [[nodiscard]] auto decoded_query() const -> std::string { return detail::decode_component(query()); }

    ///@}

    /// The segments of the path; a segment's decoded form is in segments().decoded().
    [[nodiscard]] constexpr auto segments() const noexcept -> segments_view {
        return detail::access::construct<segments_view>(path());
    }

    /// The parameters of the query, split and decoded by `rules`; none when the query is missing or empty.
    [[nodiscard]] constexpr auto params(const query_rules& rules = {}) const noexcept -> params_view {
        return detail::access::construct<params_view>(query(), rules);
    }

    /// @name Combinations
    /// An origin-form has no fragment, so both are the whole text.
    ///@{

    /// The request target: the path, and the '?' and the query when there is one.
    [[nodiscard]] constexpr auto target() const noexcept -> std::string_view {
        return detail::slice(m_text, detail::target_range(m_table, m_text.size()));
    }

    /// From the path to the end of the text.
    [[nodiscard]] constexpr auto resource() const noexcept -> std::string_view {
        return detail::slice(m_text, detail::resource_range(m_table, m_text.size()));
    }

    ///@}

private:
    friend struct detail::access;

    /// The view of `text`, whose table, made by detail::parse_origin_form_table, is `table`. It checks nothing.
    constexpr origin_form_view(std::string_view text, const detail::origin_form_table& table) noexcept
        : m_text{text}, m_table{table} {}

    std::string_view m_text{};
    detail::origin_form_table m_table{};
};

} // namespace uripp
