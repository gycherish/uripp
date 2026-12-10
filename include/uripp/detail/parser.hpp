#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/authority.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <string_view>

namespace uripp::detail {

/// The length of the scheme that `text` starts with, ALPHA *( ALPHA / DIGIT / "+" / "-" / "." ); 0 without one.
constexpr auto scheme_length(std::string_view text) noexcept -> std::size_t;

/// A limit above max_length counts as max_length.
constexpr auto input_limit(std::size_t max_input_length) noexcept -> std::size_t {
    return max_input_length < max_length ? max_input_length : max_length;
}

/// Parses text against a grammar: the offset table of its components, or the error of the first offending byte from
/// the left; a scheme that the grammar requires and the text lacks is reported before anything else. Text longer
/// than input_limit(max_input_length) is input_too_long whatever its content: uripp::parse passes the limit of its
/// options, and the default, max_length, is for text the library has assembled itself. It never allocates.
constexpr auto parse_offsets(std::string_view text, grammar g = grammar::uri_reference,
    std::size_t max_input_length = max_length) noexcept -> result<offset_table>;

/// Checks the original form of one component against its own syntax, as when a URI value sets it. The path is checked
/// without context: the prefix that makes a path legal where it goes is added by the assembly of components
/// (legality_prefix), so it is no error here.
constexpr auto validate_component(component c, std::string_view value) noexcept -> result<void>;

} // namespace uripp::detail

#include "uripp/detail/impl/parser.ipp"
