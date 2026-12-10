#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace uripp {

// GoogleTest prints a value of a uripp type through a PrintTo that argument-dependent lookup finds. A type compared in
// the tests of several files gets its PrintTo here, so that every test file prints it the same way.

inline auto PrintTo(error e, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << "error(" << static_cast<int>(e) << ": " << make_error_code(e).message() << ")";
}

template <class T>
auto PrintTo(const std::expected<T, error>& r, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    if (!r) {
        PrintTo(r.error(), os);
    } else if constexpr (std::is_void_v<T>) {
        *os << "success";
    } else {
        *os << ::testing::PrintToString(*r);
    }
}

inline auto PrintTo(host_kind kind, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    constexpr std::array<std::string_view, 5> names{"none", "name", "ipv4", "ipv6", "ipvfuture"};
    *os << "host_kind::" << names.at(static_cast<std::size_t>(kind));
}

inline auto PrintTo(reference_kind kind, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    constexpr std::array<std::string_view, 4> names{"uri", "network_path", "absolute_path", "relative_path"};
    *os << "reference_kind::" << names.at(static_cast<std::size_t>(kind));
}

inline auto PrintTo(const ipv4_address& address, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << address.to_string();
}

inline auto PrintTo(const ipv6_address& address, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << address.to_string();
}

} // namespace uripp

namespace uripp_test {

/// The error of a result, or nothing when it holds a value, so that one EXPECT_EQ checks both and prints either.
template <class T> auto error_of(const uripp::result<T>& r) -> std::optional<uripp::error> {
    if (r) {
        return std::nullopt;
    }
    return r.error();
}

/// Every byte value 0 to 255, in order.
inline auto all_bytes() -> std::string {
    std::string bytes(256, '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>(i);
    }
    return bytes;
}

/// The bytes of a set, in order.
inline auto members(const uripp::charset& set) -> std::string {
    std::string result;
    for (const char c : all_bytes()) {
        if (set.contains(c)) {
            result.push_back(c);
        }
    }
    return result;
}

/// The same bytes as `chars`, in order and without repetition.
inline auto sorted_set(std::string_view chars) -> std::string {
    std::string result;
    for (const char c : all_bytes()) {
        if (chars.find(c) != std::string_view::npos) {
            result.push_back(c);
        }
    }
    return result;
}

inline constexpr std::string_view alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
inline constexpr std::string_view digit = "0123456789";
inline constexpr std::string_view sub_delims = "!$&'()*+,;=";

inline auto unreserved() -> std::string { return std::string{alpha} + std::string{digit} + "-._~"; }

/// The IPv6 address of 8 groups.
inline auto from_groups(const std::array<std::uint16_t, 8>& groups) -> uripp::ipv6_address {
    std::array<std::uint8_t, 16> bytes{};
    for (std::size_t i = 0; i < groups.size(); ++i) {
        bytes[2 * i] = static_cast<std::uint8_t>(groups[i] >> 8U);
        bytes[(2 * i) + 1] = static_cast<std::uint8_t>(groups[i]);
    }
    return uripp::ipv6_address{bytes};
}

using uripp::detail::component;

inline constexpr std::array<component, 10> all_components{component::scheme, component::authority, component::userinfo,
    component::user, component::password, component::host, component::port, component::path, component::query,
    component::fragment};

/// The ends e1 to e7 of the parts P1 to P7 of an offset table, recovered from the ranges of the components.
inline auto ends_of(const uripp::detail::offset_table& table, std::size_t size) -> std::array<std::size_t, 7> {
    const auto range = [&](component c) -> uripp::detail::text_range { return table.range(c, size); };
    return {
        table.has(component::scheme, size) ? range(component::scheme).end + 1 : 0,
        table.has(component::user, size) ? range(component::user).end : range(component::user).begin,
        range(component::host).begin,
        range(component::host).end,
        range(component::path).begin,
        range(component::path).end,
        table.has(component::fragment, size) ? range(component::fragment).begin - 1 : range(component::fragment).begin,
    };
}

} // namespace uripp_test
