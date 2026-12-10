#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/literal.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <concepts>
#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <type_traits>

namespace uripp {

/// Parses `text` against `g`, without allocating: the view, or the error of the first offending byte from the left.
/// The text must outlive the view.
[[nodiscard]] constexpr auto parse(std::string_view text, grammar g = grammar::uri_reference,
    parse_options options = {}) noexcept -> result<uri_view> {
    const result<detail::offset_table> offsets = detail::parse_offsets(text, g, options.max_input_length);
    if (!offsets) {
        return std::unexpected{offsets.error()};
    }
    return detail::access::construct<uri_view>(text, *offsets);
}

/// Deleted for a std::string rvalue: the view would dangle at the end of the statement. A template, so that only such
/// a call matches it; a string literal, a std::string lvalue and a std::string_view call the parse above.
template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse(String&&, grammar = grammar::uri_reference, parse_options = {}) -> result<uri_view> = delete;

/// Inline, so that both `using namespace uripp::literals;` and `using namespace uripp;` make the URI literal
/// available, as with the literals of the standard library.
inline namespace literals {

/// A URI reference parsed at compile time, with the URI reference grammar and the default options; the view refers to
/// the literal, which lives as long as the program. Text that does not parse is a compile error: the diagnostic names
/// the function uri_literal_<error>, such as uri_literal_invalid_character, and Clang also shows the value of the
/// error in the call to uri_literal_failed. Long literals may exceed the compiler's limit on constant evaluation; up
/// to 20 000 bytes fit within the default limits.
consteval auto operator""_uri(const char* text, std::size_t size) noexcept -> uri_view {
    const result<uri_view> view = uripp::parse(std::string_view{text, size});
    if (!view) {
        detail::uri_literal_failed(view.error());
    }
    return *view;
}

} // namespace literals

} // namespace uripp
