#pragma once

#include "uripp/authority_view.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/literal.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/error.hpp"
#include "uripp/origin_form_view.hpp"
#include "uripp/params_view.hpp"
#include "uripp/segments_view.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <concepts>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>

namespace uripp {

/// Parses `text` against `g`, without allocating: the view, or the error of the first offending byte from the left.
/// The text must outlive the view.
[[nodiscard]] constexpr auto parse(
    std::string_view text, grammar g = grammar::uri_reference, parse_options options = {}) noexcept -> result<uri_view>;

/// Deleted for a std::string rvalue: the view would dangle at the end of the statement. A template, so that only such
/// a call matches it; a string literal, a std::string lvalue and a std::string_view call the parse above.
template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse(String&&, grammar = grammar::uri_reference, parse_options = {}) -> result<uri_view> = delete;

/// @name Parts of a URI
/// Each entry parses one part of a URI on its own, without allocating, and gives a view of the text or the error of
/// the first offending byte from the left. Text longer than `options.max_input_length` (at most max_length) is
/// input_too_long whatever its content. The text must outlive the result and everything taken from it; each entry is
/// deleted for a std::string rvalue, as parse is.
///@{

/// Parses an HTTP request target in origin-form (RFC 9112 section 3.2.1), such as "/a/b?q=1". Use it rather than
/// parse for that target: parse reads the host "evil.com" in "//evil.com/x", which this reads as a path. Empty text,
/// or text that does not start with '/', is missing_leading_slash, so an asterisk-form "*" fails: check for it before;
/// a '#' is fragment_not_allowed unless an earlier byte is already wrong. An absolute-form target is an absolute URI:
/// parse it with parse(text, grammar::absolute_uri).
[[nodiscard]] constexpr auto parse_origin_form(std::string_view text, parse_options options = {}) noexcept
    -> result<origin_form_view>;

template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse_origin_form(String&&, parse_options = {}) -> result<origin_form_view> = delete;

/// Parses an authority (RFC 3986 section 3.2), such as an HTTP Host field "example.com:8080" or the request target of
/// CONNECT. The authority runs to the end of the text, so a '/', '?' or '#' is an error of the component it falls in.
/// It accepts a userinfo, which HTTP forbids: reject it with has_userinfo().
[[nodiscard]] constexpr auto parse_authority(std::string_view text, parse_options options = {}) noexcept
    -> result<authority_view>;

template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse_authority(String&&, parse_options = {}) -> result<authority_view> = delete;

/// Parses a path on its own (RFC 3986 `path`) into its segments: pchar and '/' in any order, so its first segment may
/// contain ':', as in "a:b/c", and it may start with "//".
[[nodiscard]] constexpr auto parse_path(std::string_view text, parse_options options = {}) noexcept
    -> result<segments_view>;

template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse_path(String&&, parse_options = {}) -> result<segments_view> = delete;

/// Parses a query on its own (RFC 3986 `query`) into its parameters, split and decoded by `rules`, which do not
/// change what is valid. For an application/x-www-form-urlencoded body, call parse_query(body, {.plus_as_space =
/// true}).
[[nodiscard]] constexpr auto parse_query(
    std::string_view text, const query_rules& rules = {}, parse_options options = {}) noexcept -> result<params_view>;

template <class String>
requires(!std::is_lvalue_reference_v<String> && std::same_as<std::remove_cv_t<String>, std::string>)
auto parse_query(String&&, const query_rules& = {}, parse_options = {}) -> result<params_view> = delete;

///@}

/// Inline, so that both `using namespace uripp::literals;` and `using namespace uripp;` make the URI literal
/// available, as with the literals of the standard library.
inline namespace literals {

/// A URI reference parsed at compile time, with the URI reference grammar and the default options; the view refers to
/// the literal, which lives as long as the program. Text that does not parse is a compile error: the diagnostic names
/// the function uri_literal_<error>, such as uri_literal_invalid_character, and Clang also shows the value of the
/// error in the call to uri_literal_failed. Long literals may exceed the compiler's limit on constant evaluation; up
/// to 20 000 bytes fit within the default limits.
consteval auto operator""_uri(const char* text, std::size_t size) noexcept -> uri_view;

} // namespace literals

} // namespace uripp

#include "uripp/impl/parse.ipp"
