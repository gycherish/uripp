#pragma once

#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// What URI objects and partial views compute from the original forms that their tables give, so that each rule has
// one implementation. A returned std::string_view or ipvfuture refers to the text that the argument refers to.

namespace uripp::detail {

/// Each "%XX" decoded to one byte; '+' and every other byte unchanged. It allocates once.
/// Precondition: `original` is a validated component.
inline auto decode_component(std::string_view original) -> std::string { return decode_valid(original, false); }

/// Nothing when the port is empty; otherwise its decimal value, leading zeros allowed. Fails with port_out_of_range
/// above 65535, without overflow however many digits there are. Precondition: `port` holds digits only.
constexpr auto port_number_of(std::string_view port) noexcept -> result<std::optional<std::uint16_t>>;

/// The host without the brackets of an ipv6 or ipvfuture literal; otherwise the host itself.
constexpr auto host_address_of(std::string_view host, uripp::host_kind kind) noexcept -> std::string_view {
    if (kind == uripp::host_kind::ipv6 || kind == uripp::host_kind::ipvfuture) {
        return std::string_view{host.data() + 1, host.size() - 2};
    }
    return host;
}

/// The address when `kind` is ipv4; otherwise nothing. Precondition: `kind` is the kind that parsing gave `host`.
constexpr auto host_ipv4_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipv4_address>;

/// The address when `kind` is ipv6; otherwise nothing. Precondition: as host_ipv4_of.
constexpr auto host_ipv6_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipv6_address>;

/// The parts when `kind` is ipvfuture; otherwise nothing. Precondition: as host_ipv4_of.
constexpr auto host_ipvfuture_of(std::string_view host, uripp::host_kind kind) noexcept -> std::optional<ipvfuture>;

/// A host name decoded, failing with delimiter_in_decoded_host when a "%XX" decodes to a byte for which
/// is_forbidden_in_decoded_host holds; any other host as it is, so an IP literal never fails and a missing host is
/// empty. Precondition: as host_ipv4_of.
auto decoded_host_of(std::string_view host, uripp::host_kind kind) -> result<std::string>;

// The ranges of the combinations, for an offset table or a part table of a text of `size` bytes. They rely on where
// each table puts the empty range of a missing component: an origin-form gives the whole text for the target and the
// resource, and an authority gives the host to the end of the text for the host and port.

/// From the start of the path to the end of the query, or of the path without a query.
template <class Table> constexpr auto target_range(const Table& table, std::size_t size) noexcept -> text_range {
    return text_range{
        .begin = table.range(component::path, size).begin, .end = table.range(component::query, size).end};
}

/// From the start of the host to the end of the port, or of the host without a port; empty without an authority.
template <class Table> constexpr auto host_and_port_range(const Table& table, std::size_t size) noexcept -> text_range {
    return text_range{.begin = table.range(component::host, size).begin, .end = table.range(component::port, size).end};
}

/// From the start of the text to the start of the path when there is an authority; otherwise empty at 0.
template <class Table> constexpr auto origin_range(const Table& table, std::size_t size) noexcept -> text_range {
    if (!table.has(component::authority, size)) {
        return text_range{};
    }
    return text_range{.begin = 0, .end = table.range(component::path, size).begin};
}

/// From the start of the path to the end of the text.
template <class Table> constexpr auto resource_range(const Table& table, std::size_t size) noexcept -> text_range {
    return text_range{.begin = table.range(component::path, size).begin, .end = size};
}

} // namespace uripp::detail

#include "uripp/detail/impl/component_reading.ipp"
