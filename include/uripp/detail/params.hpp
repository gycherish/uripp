#pragma once

#include "uripp/detail/percent.hpp"
#include "uripp/types.hpp"

#include <string_view>

namespace uripp::detail {

constexpr auto is_param_separator(char c, bool semicolon) noexcept -> bool {
    return c == '&' || (semicolon && c == ';');
}

/// Whether `raw_key`, the original form of a key, decoded under `rules` equals the decoded byte string `key`.
constexpr auto param_key_equals(std::string_view raw_key, std::string_view key, const query_rules& rules) noexcept
    -> bool {
    return decoded_equals(raw_key, key, rules.plus_as_space, rules.case_insensitive_keys);
}

/// Whether two original forms of keys decode to the same bytes under `rules`.
constexpr auto param_keys_equal(std::string_view raw_a, std::string_view raw_b, const query_rules& rules) noexcept
    -> bool {
    return decoded_texts_equal(raw_a, raw_b, rules.plus_as_space, rules.case_insensitive_keys);
}

} // namespace uripp::detail
