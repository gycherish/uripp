#pragma once

#include "uripp/scheme.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace uripp {

inline auto scheme_table::builtin() -> scheme_table {
    scheme_table table;
    for (const detail::builtin_scheme_entry& entry : detail::builtin_schemes) {
        table.m_entries.emplace(std::string{entry.name}, entry.info);
    }
    return table;
}

inline auto scheme_table::erase(std::string_view scheme) -> bool {
    // Not m_entries.erase(scheme): libstdc++ has the heterogeneous overload of C++23 only from GCC 16.
    const auto entry = m_entries.find(scheme);
    if (entry == m_entries.end()) {
        return false;
    }
    m_entries.erase(entry);
    return true;
}

inline auto scheme_table::find(std::string_view scheme) const noexcept -> std::optional<scheme_info> {
    const auto entry = m_entries.find(scheme);
    if (entry == m_entries.end()) {
        return std::nullopt;
    }
    return entry->second;
}

} // namespace uripp
