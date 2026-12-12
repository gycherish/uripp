#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace uripp::detail {

/// The delimiters of an authority, found by one scan before any byte of it is checked.
struct authority_marks {
    std::size_t end{};
    /// The first '@', or no_position.
    std::size_t at{no_position};
    /// The first ':' before the first '@', or no_position.
    std::size_t userinfo_colon{no_position};
    /// The first ':' after the start of the host, or no_position.
    std::size_t colon{no_position};
    /// The first ']' after the start of the host, or no_position.
    std::size_t bracket{no_position};
};

/// With `stop_at_delimiters` it ends at the first '/', '?' or '#' (RFC 3986 section 3.2); otherwise it ends at the
/// end of the text, as when a whole authority component is validated. It checks nothing.
constexpr auto scan_authority(std::string_view text, std::size_t begin, bool stop_at_delimiters) noexcept
    -> authority_marks;

/// Checks the IP literal of `text` from the '[' at `open` to the ']' at `close`, which is no_position when the
/// literal is not closed: the kind of the host, or invalid_ip_literal.
constexpr auto check_ip_literal(std::string_view text, std::size_t open, std::size_t close) noexcept
    -> result<host_kind>;

/// Digits only, possibly none; otherwise invalid_port.
constexpr auto check_port(std::string_view port) noexcept -> result<void>;

/// The ends of the parts of an authority, as an offset table records them.
struct authority_ends {
    /// The end of `"//" user`: the ':' of the userinfo, or its '@', or the start of the host.
    std::size_t user_end{};
    /// The start of the host: after the '@', or the start of the authority.
    std::size_t host_begin{};
    std::size_t host_end{};
    /// The end of the authority, and of its port.
    std::size_t end{};
    host_kind kind{host_kind::none};
};

/// Checks the userinfo, host and port of the authority at `begin` from left to right, each byte by the rule of its
/// component.
constexpr auto check_authority(std::string_view text, std::size_t begin, const authority_marks& marks) noexcept
    -> result<authority_ends>;

struct authority_split {
    std::optional<text_range> user{};
    std::optional<text_range> password{};
    text_range host{};
    std::optional<text_range> port{};
};

/// Checks `value` as a whole authority component, so a '/', '?' or '#' is an error of the component it falls in, and
/// gives where its user, password, host and port are; each optional is empty exactly when its component is missing.
/// Unlike parse_authority_table it takes a value of any length: the change that sets it limits the result instead.
constexpr auto split_authority(std::string_view value) noexcept -> result<authority_split>;

} // namespace uripp::detail

#include "uripp/detail/impl/authority.ipp"
