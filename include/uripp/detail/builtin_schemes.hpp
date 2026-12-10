#pragma once

#include "uripp/types.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace uripp::detail {

/// An entry of the built-in scheme table.
struct builtin_scheme_entry {
    /// The scheme, in lowercase.
    std::string_view name{};
    scheme_info info{};
};

/// The built-in scheme table: the default ports of ftp (WHATWG special schemes), http and https (RFC 9110 section
/// 4.2), ws and wss (RFC 6455 section 3).
inline constexpr std::array<builtin_scheme_entry, 5> builtin_schemes{{
    {.name = "ftp", .info = {.default_port = std::uint16_t{21}, .empty_path_as_slash = false}},
    {.name = "http", .info = {.default_port = std::uint16_t{80}, .empty_path_as_slash = true}},
    {.name = "https", .info = {.default_port = std::uint16_t{443}, .empty_path_as_slash = true}},
    {.name = "ws", .info = {.default_port = std::uint16_t{80}, .empty_path_as_slash = true}},
    {.name = "wss", .info = {.default_port = std::uint16_t{443}, .empty_path_as_slash = true}},
}};

} // namespace uripp::detail
