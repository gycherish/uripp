#pragma once

#include "uripp/detail/layout.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

/// Writes the text of `plan` into the empty `out`: one allocation, none when `out` has the capacity already.
auto write_layout(std::string& out, const layout& plan) -> void;

/// Parses text that the library has assembled, and checks that its components are at `extents`. Either failing is a
/// defect of the library, which assert catches; without assert, a failed parse returns its error.
auto parse_assembled(std::string_view text, const component_extents& extents) noexcept -> result<offset_table>;

/// parse_assembled for text rewritten in place: on failure no table fits the text, so it is cleared.
auto reparse_in_place(std::string& text, const component_extents& extents) noexcept -> result<offset_table>;

/// The capacity of `text` when `size` fits it; otherwise half as much again, capped at max_length and
/// text.max_size(), but at least `size`.
auto grown_capacity(const std::string& text, std::size_t size) noexcept -> std::size_t;

/// Writes a text of `size` bytes with `write(buffer)`, which may read `text`, into a new buffer of
/// grown_capacity(text, size), and swaps it into `text` when parse_assembled succeeds.
template <class Write>
auto rewrite_in_new_buffer(std::string& text, std::size_t size, const component_extents& extents, const Write& write)
    -> result<offset_table>;

struct concatenated {
    std::string text{};
    component_extents components{};
};

/// Assembles `parts` into a new string whose capacity is its length. It checks no length: when the length does not
/// fit a std::string, std::string throws std::length_error.
auto concat(const uri_parts& parts) -> concatenated;

struct assembled {
    std::string text{};
    offset_table offsets{};
};

/// Assembles `parts` into a new string whose capacity is its length, and parses it. Fails with result_too_long,
/// before it allocates, when the text would be longer than max_length.
auto assemble(const uri_parts& parts) -> result<assembled>;

/// Rewrites `text` to the assembly of `parts`, whose pieces may refer to `text`, in place when it can. Fails with
/// result_too_long, leaving `text` unchanged, above max_length.
auto rewrite(std::string& text, const uri_parts& parts) -> result<offset_table>;

} // namespace uripp::detail

#include "uripp/detail/impl/assemble.ipp"
