#pragma once

#include "uripp/detail/ascii.hpp"
#include "uripp/detail/builtin_schemes.hpp"
#include "uripp/types.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace uripp {

/// What the built-in scheme table says of `scheme`, compared ignoring the case of ASCII letters; nothing for a scheme
/// that is not in it. The table: ftp 21; http 80; https 443; ws 80; wss 443; all but ftp take an empty path as "/".
[[nodiscard]] constexpr auto builtin_scheme(std::string_view scheme) noexcept -> std::optional<scheme_info> {
    for (const detail::builtin_scheme_entry& entry : detail::builtin_schemes) {
        if (detail::ascii_iequals(entry.name, scheme)) {
            return entry.info;
        }
    }
    return std::nullopt;
}

/// The default port of `scheme` in the built-in scheme table, compared ignoring the case of ASCII letters; nothing
/// when the scheme is not in the table.
[[nodiscard]] constexpr auto default_port(std::string_view scheme) noexcept -> std::optional<std::uint16_t> {
    const std::optional<scheme_info> info = builtin_scheme(scheme);
    if (!info) {
        return std::nullopt;
    }
    return info->default_port;
}

/// A scheme table of the caller's own, to add, replace or remove entries. It is a plain value: copies are independent,
/// and the library has no global table. Schemes are compared ignoring the case of ASCII letters. With MSVC, moving a
/// table can throw std::bad_alloc, as its std::map allocates a head node even when moved.
class scheme_table { // NOLINT(bugprone-exception-escape): moving can throw with MSVC, see above
public:
    /// An empty table.
    scheme_table() = default;

    /// A new table with the entries of the built-in one.
    [[nodiscard]] static auto builtin() -> scheme_table {
        scheme_table table;
        for (const detail::builtin_scheme_entry& entry : detail::builtin_schemes) {
            table.m_entries.emplace(std::string{entry.name}, entry.info);
        }
        return table;
    }

    /// Adds an entry for `scheme`, or replaces the entry of the same scheme. The name is not checked: a name that is no
    /// valid scheme never matches the scheme of a parsed URI.
    auto set(std::string_view scheme, const scheme_info& info) -> void {
        m_entries.insert_or_assign(std::string{scheme}, info);
    }

    /// Removes the entry of `scheme`; whether there was one.
    auto erase(std::string_view scheme) -> bool { return m_entries.erase(scheme) != 0; }

    [[nodiscard]] auto find(std::string_view scheme) const noexcept -> std::optional<scheme_info> {
        const auto entry = m_entries.find(scheme);
        if (entry == m_entries.end()) {
            return std::nullopt;
        }
        return entry->second;
    }

    /// The default port of `scheme`; nothing when the scheme is not in the table or has no default port.
    [[nodiscard]] auto default_port(std::string_view scheme) const noexcept -> std::optional<std::uint16_t> {
        const auto entry = m_entries.find(scheme);
        if (entry == m_entries.end()) {
            return std::nullopt;
        }
        return entry->second.default_port;
    }

private:
    /// Orders schemes ignoring the case of ASCII letters. It is transparent, so that a lookup by std::string_view
    /// copies no string.
    struct scheme_less {
        using is_transparent = void;

        [[nodiscard]] auto operator()(std::string_view a, std::string_view b) const noexcept -> bool {
            return std::ranges::lexicographical_compare(a, b, {}, detail::ascii_to_lower, detail::ascii_to_lower);
        }
    };

    std::map<std::string, scheme_info, scheme_less> m_entries{};
};

} // namespace uripp
