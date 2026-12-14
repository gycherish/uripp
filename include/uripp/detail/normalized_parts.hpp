#pragma once

#include "uripp/detail/ip_format.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/error.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace uripp::detail {

/// How normalization rewrites the bytes of one component.
struct byte_rules {
    bool decode_unreserved{};
    bool uppercase_hex{};
    /// ASCII letters outside a kept "%XX" become lowercase, those decoded from one included.
    bool lowercase{};
};

/// Calls visit(c) on each byte of `text` rewritten by `rules`, in order. `visit` must not throw.
template <class Visit>
constexpr auto for_each_normalized_byte(std::string_view text, const byte_rules& rules, const Visit& visit) noexcept
    -> void;

/// Whether `rules` rewrite `text` into other bytes.
constexpr auto rewrites(std::string_view text, const byte_rules& rules) noexcept -> bool;

/// The components whose bytes normalization rewrites, in the order of the text.
enum class rewritten : std::uint8_t {
    scheme,
    user,
    password,
    host,
    path,
    query,
    fragment,
};

inline constexpr std::size_t rewritten_count = 7;

/// What normalization does to each component of one URI object, decided without allocating.
struct normalization_plan {
    normalize_steps steps{};
    std::array<byte_rules, rewritten_count> rules{};
    /// Whether the rules rewrite the component; never for the host when it is canonical_host.
    std::array<bool, rewritten_count> changed{};
    /// '[', the RFC 5952 text of an IPv6 host, and ']', when the step applies.
    std::array<char, max_ipv6_text_length + 2> ipv6{};
    std::size_t ipv6_length{};
    bool canonical_host{};
    /// The canonical text differs from the host.
    bool host_canonicalized{};
    bool removes_port{};
    /// The empty path becomes "/".
    bool slashes_path{};
    /// The path loses dot segments that it has before the rules rewrite it.
    bool removes_dot_segments{};

    /// Whether the normalized text is the text of the object.
    [[nodiscard]] constexpr auto changes_nothing() const noexcept -> bool;

    [[nodiscard]] constexpr auto canonical_ipv6() const noexcept -> std::string_view {
        return std::string_view{ipv6.data(), ipv6_length};
    }
};

/// The entry of the scheme of `u` in the built-in table when `steps` has a step that needs one: none without a scheme.
template <class Uri>
constexpr auto scheme_entry(const Uri& u, const normalize_steps& steps) noexcept -> std::optional<scheme_info>;

/// The entry of the scheme of `u` in `table`, on the same terms.
template <class Uri>
auto scheme_entry(const Uri& u, const normalize_steps& steps, const scheme_table& table) noexcept
    -> std::optional<scheme_info>;

/// The plan of `u` under `steps`, with `entry` the entry of its scheme.
template <class Uri>
constexpr auto plan_normalization(
    const Uri& u, const normalize_steps& steps, const std::optional<scheme_info>& entry) noexcept -> normalization_plan;

/// The normalized parts of `u` by `plan`, which must be its plan and must not change nothing. The components that the
/// plan rewrites, and the path when it loses dot segments, are written one after another into `storage`, which is
/// reserved once for no more than their length in `u`. The pieces refer to the text of `u`, to `plan` and to `storage`,
/// which must neither move nor change while they are used.
template <class Uri>
auto normalized_parts(const Uri& u, const normalization_plan& plan, std::string& storage) -> uri_parts;

/// The text of `u` normalized by `steps`, concatenated without a length limit; nothing when it is the text of `u`.
template <class Uri>
auto normalized_text(const Uri& u, const normalize_steps& steps, const std::optional<scheme_info>& entry)
    -> std::optional<std::string>;

/// The value of `u` normalized by `plan`, its plan: a copy of `u` when the plan changes nothing.
template <class Uri> auto normalized_uri(const Uri& u, const normalization_plan& plan) -> result<uri>;

/// Rewrites `u` by `plan`, its plan; nothing when the plan changes nothing.
auto normalize_uri_in_place(uri& u, const normalization_plan& plan) -> result<void>;

/// The entry of the scheme of `u` in `table`, or in the built-in table when `table` is null.
template <class Uri>
auto scheme_entry_in(const Uri& u, const normalize_steps& steps, const scheme_table* table) noexcept
    -> std::optional<scheme_info>;

/// The order of the normalized texts of `a` and `b`, byte by byte as unsigned values.
template <class A, class B>
auto compare_normalized(const A& a, const B& b, const normalize_steps& steps, const scheme_table* table)
    -> std::weak_ordering;

template <class A, class B>
auto equal_normalized(const A& a, const B& b, const normalize_steps& steps, const scheme_table* table) -> bool;

/// The std::hash of the normalized text.
template <class Uri>
auto hash_normalized(const Uri& u, const normalize_steps& steps, const scheme_table* table) -> std::size_t;

} // namespace uripp::detail

#include "uripp/detail/impl/normalized_parts.ipp"
