#pragma once

#include "uripp/detail/normalized_parts.hpp"
#include "uripp/error.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_base.hpp"

#include <compare>
#include <concepts>
#include <cstddef>
#include <optional>
#include <utility>

namespace uripp {

/// The syntax-based normalization of RFC 3986 section 6.2.2: the steps from lowercase_scheme to remove_dot_segments.
inline constexpr normalize_steps syntax_normalization{
    .lowercase_scheme = true,
    .decode_unreserved = true,
    .uppercase_percent_encoding = true,
    .lowercase_host = true,
    .canonical_ipv6 = true,
    .remove_dot_segments = true,
};

/// The syntax-based and the scheme-based normalization of RFC 3986 sections 6.2.2 and 6.2.3: every step.
inline constexpr normalize_steps scheme_normalization{
    .lowercase_scheme = true,
    .decode_unreserved = true,
    .uppercase_percent_encoding = true,
    .lowercase_host = true,
    .canonical_ipv6 = true,
    .remove_dot_segments = true,
    .empty_path_as_slash = true,
    .remove_empty_port = true,
    .remove_default_port = true,
};

/// `u` normalized by `steps` into a new value that refers to nothing of `u`; the scheme-based steps take the default
/// port and the empty path of the scheme from the built-in scheme table. Decoding comes before the removal of dot
/// segments, so "/a/%2E%2E/b" becomes "/b". What no step covers stays: the case of the userinfo, the path, the query
/// and the fragment, reserved bytes encoded or not, empty components, and the leading zeros of a port that is not the
/// default. The host may change kind, as "%31.2.3.4" becomes the IPv4 address "1.2.3.4". A path that would read as an
/// authority gets "/." in front, as "foo:/a/..//b" becomes "foo:/.//b". Normalizing the result again changes nothing.
/// Fails with result_too_long when the result is longer than max_length.
template <class Uri>
requires std::derived_from<Uri, uri_base>
[[nodiscard]] auto normalize(const Uri& u, const normalize_steps& steps) -> result<uri> {
    return detail::normalized_uri(u, detail::plan_normalization(u, steps, detail::scheme_entry(u, steps)));
}

/// `u` normalized by `steps`, with the entries of `table` for the scheme-based steps.
template <class Uri>
requires std::derived_from<Uri, uri_base>
[[nodiscard]] auto normalize(const Uri& u, const normalize_steps& steps, const scheme_table& table) -> result<uri> {
    return detail::normalized_uri(u, detail::plan_normalization(u, steps, detail::scheme_entry(u, steps, table)));
}

/// Changes `u` to the text of normalize(u, steps), in its own buffer when the text fits its capacity, and not at all
/// when it is normalized already. On failure, with result_too_long, `u` is unchanged.
[[nodiscard]] inline auto normalize_in_place(uri& u, const normalize_steps& steps) -> result<void> {
    return detail::normalize_uri_in_place(u, detail::plan_normalization(u, steps, detail::scheme_entry(u, steps)));
}

/// normalize_in_place with the entries of `table` for the scheme-based steps.
[[nodiscard]] inline auto normalize_in_place(uri& u, const normalize_steps& steps, const scheme_table& table)
    -> result<void> {
    return detail::normalize_uri_in_place(
        u, detail::plan_normalization(u, steps, detail::scheme_entry(u, steps, table)));
}

/// @name Equivalence
/// Two URI references are equivalent under a choice of steps when their texts normalized by those steps are equal
/// (RFC 3986 section 6.2): no steps is comparison byte for byte, syntax_normalization the syntax-based level and
/// scheme_normalization the scheme-based one. Either side may be a uri or a uri_view, a URI or a relative reference.
/// The normalized text has no length limit, so nothing fails but allocation, which a reference already normalized
/// does not need.
///@{

template <class A, class B>
requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
[[nodiscard]] auto normalized_equals(const A& a, const B& b, const normalize_steps& steps) -> bool {
    return detail::equal_normalized(a, b, steps, nullptr);
}

template <class A, class B>
requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
[[nodiscard]] auto normalized_equals(const A& a, const B& b, const normalize_steps& steps, const scheme_table& table)
    -> bool {
    return detail::equal_normalized(a, b, steps, &table);
}

/// The order of the normalized texts, byte by byte as unsigned values: equivalent exactly when normalized_equals.
template <class A, class B>
requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
[[nodiscard]] auto normalized_compare(const A& a, const B& b, const normalize_steps& steps) -> std::weak_ordering {
    return detail::compare_normalized(a, b, steps, nullptr);
}

template <class A, class B>
requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
[[nodiscard]] auto normalized_compare(const A& a, const B& b, const normalize_steps& steps, const scheme_table& table)
    -> std::weak_ordering {
    return detail::compare_normalized(a, b, steps, &table);
}

/// The hash of the normalized text, for unordered containers with normalized_equal_to<Steps>: equivalent references
/// hash alike. It is transparent, so a container of uri finds a uri_view. Default-constructed, it uses the built-in
/// scheme table; constructed with a table, a copy of it, which normalized_equal_to must be given too.
template <normalize_steps Steps> class normalized_hash {
public:
    using is_transparent = void;

    normalized_hash() = default;

    explicit normalized_hash(scheme_table table) : m_table{std::move(table)} {}

    template <class Uri>
    requires std::derived_from<Uri, uri_base>
    [[nodiscard]] auto operator()(const Uri& u) const -> std::size_t {
        return detail::hash_normalized(u, Steps, m_table ? &*m_table : nullptr);
    }

private:
    std::optional<scheme_table> m_table{};
};

/// normalized_equals by `Steps`, as a function object, for unordered containers with normalized_hash<Steps>; its
/// table works as that of normalized_hash.
template <normalize_steps Steps> class normalized_equal_to {
public:
    using is_transparent = void;

    normalized_equal_to() = default;

    explicit normalized_equal_to(scheme_table table) : m_table{std::move(table)} {}

    template <class A, class B>
    requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
    [[nodiscard]] auto operator()(const A& a, const B& b) const -> bool {
        return detail::equal_normalized(a, b, Steps, m_table ? &*m_table : nullptr);
    }

private:
    std::optional<scheme_table> m_table{};
};

/// normalized_compare(a, b, Steps) < 0, a strict weak order for ordered containers; its table works as that of
/// normalized_hash.
template <normalize_steps Steps> class normalized_less {
public:
    using is_transparent = void;

    normalized_less() = default;

    explicit normalized_less(scheme_table table) : m_table{std::move(table)} {}

    template <class A, class B>
    requires std::derived_from<A, uri_base> && std::derived_from<B, uri_base>
    [[nodiscard]] auto operator()(const A& a, const B& b) const -> bool {
        return std::is_lt(detail::compare_normalized(a, b, Steps, m_table ? &*m_table : nullptr));
    }

private:
    std::optional<scheme_table> m_table{};
};

///@}

} // namespace uripp
