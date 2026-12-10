#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/params.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

struct key_match_scan {
    std::size_t count{};
    /// Where the first and the last matching parameters start in the query; no_position without a match.
    std::size_t first{no_position};
    std::size_t last{no_position};
    std::size_t last_key_size{};
};

auto find_key_matches(std::string_view query, const query_rules& rules, std::string_view key) noexcept
    -> key_match_scan;

/// Goes through the parameters of `query` that a rewrite by key keeps, in order: those that do not match, and with
/// `keep_first` the first match. For each, it calls on_separator with the separator that followed the kept parameter
/// before it, if any, then on_param(begin, parameter, is_first_match), and it returns how many it kept. A call that
/// writes only before its parameter can compact the query in place. Keys are compared with that of the last match,
/// since the key of the rewrite may lie in the query being compacted. Precondition: scan.count > 0.
template <class OnSeparator, class OnParam>
auto walk_kept_params(std::string_view query, const query_rules& rules, const key_match_scan& scan, bool keep_first,
    OnSeparator on_separator, OnParam on_param) noexcept -> std::size_t;

struct compacted_params {
    std::size_t end{};
    /// What follows the key of the first match, when it is kept.
    text_range first_value{};
};

/// Compacts in place the query that lies at `query` in `buffer` to the parameters that walk_kept_params keeps.
auto compact_params(char* buffer, const text_range& query, const query_rules& rules, const key_match_scan& scan,
    bool keep_first) noexcept -> compacted_params;

struct params_rewritten {
    offset_table offsets{};
    std::size_t erased{};
};

/// Removes the parameters of the query of `text` whose decoded key under `rules` is `key`, but with `value` keeps the
/// first of them with `value` in place of what followed its key; a removal that leaves the query empty removes it
/// with its '?'. Removing never allocates; it fails with result_too_long, leaving `text` unchanged, above max_length.
auto rewrite_params(std::string& text, const offset_table& offsets, const query_rules& rules, std::string_view key,
    const piece_list* value) -> result<params_rewritten>;

} // namespace uripp::detail

#include "uripp/detail/impl/rewrite_params.ipp"
