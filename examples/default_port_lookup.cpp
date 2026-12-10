// Default port lookup: the default ports of the built-in scheme table, the port a URI actually uses, and a scheme
// table of one's own.

#include "uripp.hpp"

#include <cstdint>
#include <format>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace {

auto show(const std::optional<std::uint16_t>& port) -> std::string {
    return port ? std::to_string(*port) : std::string{"none"};
}

} // namespace

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    // The built-in table: ftp, http, https, ws and wss; schemes ignore case.
    for (const std::string_view scheme : {"http", "HTTPS", "ftp", "wss", "gopher"}) {
        std::cout << std::format("default port of {:<6} {}\n", scheme, show(uripp::default_port(scheme)));
    }
    if (const auto info = uripp::builtin_scheme("https")) {
        std::cout << std::format("https: an empty path means \"/\": {}\n", info->empty_path_as_slash);
    }

    // The effective port: the port of the URI, else the default port of its scheme, else none.
    for (const std::string_view text :
        {"https://example.com/", "https://example.com:8443/", "ldap://example.com/", "http://example.com:99999/"}) {
        const auto uri = uripp::parse(text);
        if (!uri) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
            return 1;
        }
        const uripp::result<std::optional<std::uint16_t>> port = uri->effective_port();
        if (port) {
            std::cout << std::format("{:<28} uses port {}\n", text, show(*port));
        } else {
            std::cout << std::format("{:<28} {}\n", text, make_error_code(port.error()).message());
        }
    }

    // A table of one's own starts from the built-in one or from nothing; it is a plain value with no global state.
    uripp::scheme_table table = uripp::scheme_table::builtin();
    table.set("ldap", {.default_port = std::uint16_t{389}});
    table.set("HTTP", {.default_port = std::uint16_t{8080}, .empty_path_as_slash = true});
    table.erase("ftp");
    for (const std::string_view text : {"ldap://example.com/", "http://example.com/", "ftp://example.com/"}) {
        const auto uri = uripp::parse(text);
        if (!uri) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
            return 1;
        }
        const uripp::result<std::optional<std::uint16_t>> port = uri->effective_port(table);
        if (!port) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(port.error()).message());
            return 1;
        }
        std::cout << std::format("with the own table, {:<20} uses port {}\n", text, show(*port));
    }
    return 0;
}
