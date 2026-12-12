#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// The results are bytes rather than address types, so that ip_address.hpp can include this header to define the
// public parse functions.

namespace uripp::detail {

struct dec_octet_scan {
    /// After the octet.
    std::size_t pos{};
    std::uint8_t value{};
    bool ok{};
};

/// Scans a dec-octet at `pos`: 1 to 3 decimal digits, no leading zero, at most 255. It stops before the first byte
/// that is not a digit.
constexpr auto scan_dec_octet(std::string_view text, std::size_t pos) noexcept -> dec_octet_scan;

/// The 4 bytes, in network order, when the whole text is an RFC 3986 IPv4address: four dec-octets separated by '.'.
/// Otherwise nothing, since such a host is a host name rather than an error; it stops at the first byte that does not
/// fit, so it reads at most 16 bytes.
constexpr auto parse_ipv4(std::string_view text) noexcept -> std::optional<std::array<std::uint8_t, 4>>;

/// The 16 bytes when the whole text is an RFC 3986 IPv6address; otherwise invalid_ip_literal. It reads at most 51
/// bytes.
constexpr auto parse_ipv6(std::string_view text) noexcept -> result<std::array<std::uint8_t, 16>>;

/// The parts when the whole text is an RFC 3986 IPvFuture; the leading 'v' may be either case. Otherwise
/// invalid_ip_literal.
constexpr auto parse_ipvfuture(std::string_view text) noexcept -> result<ipvfuture>;

/// The kind of host that an address text without brackets sets: ipv6 or ipv4 when the whole text is one, otherwise
/// name, which includes the empty text. Never ipvfuture: "va.gov" matches IPvFuture and is a real domain name. It does
/// not check that a name is valid.
constexpr auto host_address_kind(std::string_view text) noexcept -> host_kind;

} // namespace uripp::detail

#include "uripp/detail/impl/ip_parse.ipp"
