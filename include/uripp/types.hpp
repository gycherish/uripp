#pragma once

/// @file
/// The enumerations and the plain aggregates of the URI concepts: data members only, no member functions. Only
/// standard headers are included, so that any uripp header can include this one.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace uripp {

/// The rules of RFC 3986 appendix A that text can be parsed against.
enum class grammar : std::uint8_t {
    uri_reference, ///< URI-reference: a URI or a relative reference. The default.
    uri, ///< URI: a scheme is required; a fragment is allowed.
    absolute_uri, ///< absolute-URI: a scheme is required; a fragment is not.
    relative_ref, ///< relative-ref: a scheme is not allowed.
};

/// What a URI reference is: a URI, or one of the three kinds of relative reference (RFC 3986 section 4.2).
enum class reference_kind : std::uint8_t {
    uri, ///< It has a scheme.
    network_path, ///< No scheme; an authority, as in "//host/path".
    absolute_path, ///< No scheme and no authority; the path starts with '/'.
    relative_path, ///< Any other, the empty reference included.
};

/// The kind of a host, decided when the text is parsed (RFC 3986 section 3.2.2), whatever the scheme.
enum class host_kind : std::uint8_t {
    none, ///< There is no authority, hence no host.
    name, ///< A host name (reg-name), possibly empty.
    ipv4, ///< An IPv4 address in dotted decimal.
    ipv6, ///< An IPv6 address in brackets.
    ipvfuture, ///< An IPvFuture in brackets.
};

struct parse_options {
    /// Longer input fails with input_too_long, before any of its content is read. A value above max_length counts as
    /// max_length.
    std::size_t max_input_length{8'000'000};
};

/// How a query is split into parameters and how their keys are compared. Each operation takes the rules as a value;
/// there are no global rules.
struct query_rules {
    /// ';' separates parameters as '&' does.
    bool semicolon_separator{false};
    /// '+' decodes to a space, as in HTML forms.
    bool plus_as_space{false};
    /// Keys are compared ignoring the case of ASCII letters.
    bool case_insensitive_keys{false};
    /// The most parameters that params_view::to_vector returns.
    std::size_t max_params{10'000};
};

struct encode_options {
    /// Write a space as '+', and '+' itself as "%2B", as HTML forms do.
    bool space_as_plus{false};
};

struct decode_options {
    /// Decode '+' as a space, as HTML forms do.
    bool plus_as_space{false};
};

/// What a scheme table says of a scheme.
struct scheme_info {
    /// The port that a URI of the scheme uses when it gives none.
    std::optional<std::uint16_t> default_port{};
    /// Whether an empty path means the same as "/" when there is an authority.
    bool empty_path_as_slash{false};
};

/// The parts of an IPvFuture "v" version "." address. Both refer to the text it was split from, which must outlive
/// them.
struct ipvfuture {
    /// The hexadecimal digits between the 'v' and the first '.', in their original case.
    std::string_view version{};
    /// The text after the first '.'.
    std::string_view address{};
};

} // namespace uripp
