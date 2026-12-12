#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <system_error>
#include <type_traits>

namespace uripp {

/// The largest text length, in bytes, that a URI value can hold: 2^31 - 1.
/// An operation whose result would be longer fails with error::result_too_long, and parsing fails with
/// error::input_too_long beyond it. It is below 2^32 - 1 so that an offset plus a delimiter still fits std::uint32_t,
/// and it fits std::ptrdiff_t on 32-bit platforms.
inline constexpr std::size_t max_length = 2'147'483'647;

/// The errors of the whole library. As with std::error_code, the code alone says what went wrong; no position comes
/// with it. The values start at 1: as a std::error_code, 0 means no error.
///
/// An error converts to a std::error_code, as in `std::error_code ec = r.error();`, whose message() is its English
/// description and whose category is uri_error_category().
enum class error : std::uint8_t {
    /// The input of a parse is longer than its maximum input length: the smaller of
    /// parse_options::max_input_length and max_length.
    input_too_long = 1,
    /// The result of an operation, or the capacity reserved for a URI value, would be longer than max_length.
    result_too_long,
    invalid_character,
    /// A '%' not followed by two hexadecimal digits.
    invalid_percent_encoding,
    /// A URI or an absolute URI without a scheme, or an empty scheme.
    missing_scheme,
    /// A relative reference with a scheme.
    scheme_not_allowed,
    /// An absolute URI or an origin-form with a fragment.
    fragment_not_allowed,
    /// After '[', neither an IPv6 address nor an IPvFuture, or no ']'; an address text parsed alone that is not a
    /// valid IPv4 or IPv6 address; or IPvFuture text given to set a host that is not a valid IPvFuture.
    invalid_ip_literal,
    /// A port with a byte other than a digit.
    invalid_port,
    /// A ':' in the first segment of a relative-path reference.
    colon_in_first_segment,
    /// A port number above 65535, when the number is read.
    port_out_of_range,
    /// A decoded host name with a delimiter or a control byte.
    delimiter_in_decoded_host,
    /// More query parameters than the limit.
    too_many_params,
    /// A base of reference resolution without a scheme.
    base_not_uri,
    /// An origin-form that is empty or does not start with '/'.
    missing_leading_slash,
    /// A caller's buffer shorter than the encoded or decoded result.
    no_space,
};

template <class T> using result = std::expected<T, error>;

/// The category of the std::error_code of an error: its name() is "uripp", and its message() the English description
/// of the error, or "unknown error" for a value that is no error. It is one object in each program or shared library
/// that includes uripp, so on Windows two DLLs have two.
auto uri_error_category() noexcept -> const std::error_category&;

/// The std::error_code of an error, in uri_error_category(); never 0, so it always tests true.
inline auto make_error_code(error e) noexcept -> std::error_code {
    return std::error_code{static_cast<int>(e), uri_error_category()};
}

} // namespace uripp

template <> struct std::is_error_code_enum<uripp::error> : std::true_type {};

#include "uripp/impl/error.ipp"
