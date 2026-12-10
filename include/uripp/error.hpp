#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>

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
    /// The result of an operation would be longer than max_length.
    result_too_long,
    /// A byte that is not allowed where it appears.
    invalid_character,
    /// A '%' not followed by two hexadecimal digits.
    invalid_percent_encoding,
    /// A URI or an absolute URI without a scheme, or an empty scheme.
    missing_scheme,
    /// A relative reference with a scheme.
    scheme_not_allowed,
    /// An absolute URI with a fragment.
    fragment_not_allowed,
    /// After '[', neither an IPv6 address nor an IPvFuture, or no ']'.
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
};

template <class T> using result = std::expected<T, error>;

/// The category of the std::error_code of an error: its name() is "uripp", and its message() the English description
/// of the error. It is one object in each program or shared library that includes uripp, so on Windows two DLLs have
/// two.
inline auto uri_error_category() noexcept -> const std::error_category& {
    // A local class keeps the category type out of every namespace.
    class category final : public std::error_category {
    public:
        [[nodiscard]] auto name() const noexcept -> const char* override { return "uripp"; }

        /// The description of the error whose value is `value`; "unknown error" for a value that is no error.
        [[nodiscard]] auto message(int value) const -> std::string override {
            // Any int can come here. One outside the underlying type would wrap around onto an error.
            if (!std::in_range<std::underlying_type_t<uripp::error>>(value)) {
                return "unknown error";
            }
            // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): a value that is no error is expected here
            switch (static_cast<uripp::error>(value)) {
            case uripp::error::input_too_long:
                return "the input is longer than the maximum input length";
            case uripp::error::result_too_long:
                return "the result is longer than the maximum length";
            case uripp::error::invalid_character:
                return "a character is not allowed where it appears";
            case uripp::error::invalid_percent_encoding:
                return "'%' is not followed by two hexadecimal digits";
            case uripp::error::missing_scheme:
                return "the URI has no scheme";
            case uripp::error::scheme_not_allowed:
                return "a relative reference cannot have a scheme";
            case uripp::error::fragment_not_allowed:
                return "an absolute URI cannot have a fragment";
            case uripp::error::invalid_ip_literal:
                return "the IP literal is not a valid IPv6 address or IPvFuture, or lacks ']'";
            case uripp::error::invalid_port:
                return "the port contains a character other than a digit";
            case uripp::error::colon_in_first_segment:
                return "the first segment of a relative path contains ':'";
            case uripp::error::port_out_of_range:
                return "the port number is greater than 65535";
            case uripp::error::delimiter_in_decoded_host:
                return "the decoded host name contains a delimiter or a control character";
            case uripp::error::too_many_params:
                return "the query has more parameters than the limit";
            case uripp::error::base_not_uri:
                return "the base of reference resolution has no scheme";
            }
            return "unknown error";
        }
    };
    static const category instance{};
    return instance;
}

/// The std::error_code of an error, in uri_error_category(); never 0, so it always tests true.
inline auto make_error_code(error e) noexcept -> std::error_code {
    return std::error_code{static_cast<int>(e), uri_error_category()};
}

} // namespace uripp

/// Lets an error convert to std::error_code.
template <> struct std::is_error_code_enum<uripp::error> : std::true_type {};
