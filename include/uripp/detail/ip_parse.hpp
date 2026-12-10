#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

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

/// The address when the whole text is an RFC 3986 IPv4address: four dec-octets separated by '.'. Otherwise nothing,
/// since such a host is a host name rather than an error; it stops at the first byte that does not fit.
constexpr auto parse_ipv4(std::string_view text) noexcept -> std::optional<ipv4_address>;

/// The address when the whole text is an RFC 3986 IPv6address; otherwise invalid_ip_literal.
constexpr auto parse_ipv6(std::string_view text) noexcept -> result<ipv6_address>;

/// The parts when the whole text is an RFC 3986 IPvFuture; the leading 'v' may be either case. Otherwise
/// invalid_ip_literal.
constexpr auto parse_ipvfuture(std::string_view text) noexcept -> result<ipvfuture>;

} // namespace uripp::detail

#include "uripp/detail/impl/ip_parse.ipp"
