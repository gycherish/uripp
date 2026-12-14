#pragma once

/// @file
/// The enumerations and the plain aggregates of the URI concepts.

// Only standard headers are included, so that any uripp header can include this one.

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
    ipv4, ///< Strict RFC 3986 IPv4address; "01.2.3.4" and "1.2.3" are names.
    ipv6,
    ipvfuture,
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
    /// '+' decodes to a space, and params_ref writes a space as '+', as HTML forms do.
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
    bool plus_as_space{false};
};

/// The steps of normalization of RFC 3986 sections 6.2.2 and 6.2.3, each on or off. Whichever are on, they run in the
/// order of the members. All off is no normalization: comparison byte for byte.
struct normalize_steps {
    bool lowercase_scheme{};
    /// A "%XX" that encodes an unreserved byte becomes that byte, in every component.
    bool decode_unreserved{};
    /// The hexadecimal digits of every other "%XX" become uppercase.
    bool uppercase_percent_encoding{};
    /// ASCII letters outside the "%XX" of the host become lowercase.
    bool lowercase_host{};
    /// An IPv6 host becomes its RFC 5952 text.
    bool canonical_ipv6{};
    /// Only from a path that starts with '/'; on any other path it would change the meaning.
    bool remove_dot_segments{};
    /// An empty path after an authority becomes "/" when the scheme table says that the scheme takes it so.
    bool empty_path_as_slash{};
    /// An empty port goes with its ':'.
    bool remove_empty_port{};
    /// A port whose number is the default port of the scheme in the scheme table goes with its ':'.
    bool remove_default_port{};
};

struct scheme_info {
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
