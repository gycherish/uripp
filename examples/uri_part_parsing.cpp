// URI part parsing: parse an HTTP request target in origin-form and a Host field value on their own, match the path
// against a route segment by segment without decoding into new strings, and see why a request target is not parsed as
// a URI reference.

#include "uripp.hpp"

#include <array>
#include <cstddef>
#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

namespace {

/// The segments of the route /users/{}/files/{}: "{}" matches any segment.
constexpr std::array<std::string_view, 4> route{"users", "{}", "files", "{}"};

/// Whether the segments match the route one for one, a literal one when the decoded segment equals it.
auto matches_route(const uripp::segments_view& segments) -> bool {
    std::size_t i = 0;
    for (const std::string_view segment : segments) {
        if (i == route.size() || (route[i] != "{}" && !uripp::decoded_equals(segment, route[i]))) {
            return false;
        }
        ++i;
    }
    return i == route.size();
}

} // namespace

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    // "%75sers" decodes to "users", so it matches the literal segment; "photos" does not match "files".
    struct request {
        std::string_view target;
        bool matches;
    };
    for (const request r : {request{.target = "/users/42/files/Q3%20report.pdf?download=1", .matches = true},
             request{.target = "/%75sers/7/files/a", .matches = true},
             request{.target = "/users/42/photos/a", .matches = false}}) {
        const auto target = uripp::parse_origin_form(r.target);
        if (!target) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(target.error()).message());
            return 1;
        }
        const bool matched = matches_route(target->segments());
        if (matched && !r.matches) {
            std::cout << "unexpected success\n";
            return 1;
        }
        if (!matched && r.matches) {
            std::cout << std::format("unexpected text: {}\n", target->path());
            return 1;
        }
        std::cout << std::format(
            "{:<44} path {:<32} route {}\n", target->target(), target->path(), matched ? "matches" : "does not match");
    }

    // The captured segments decode into a buffer of the caller's; a query parameter is read by its key.
    const auto target = uripp::parse_origin_form("/users/42/files/Q3%20report.pdf?download=1");
    if (!target) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(target.error()).message());
        return 1;
    }
    std::array<char, 64> buffer{};
    const uripp::result<std::size_t> size = uripp::decode(buffer, target->segments()[3]);
    if (!size) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(size.error()).message());
        return 1;
    }
    const std::string_view name{buffer.data(), *size};
    if (name != "Q3 report.pdf") {
        std::cout << std::format("unexpected text: {}\n", name);
        return 1;
    }
    std::cout << std::format(
        "user {}, file \"{}\", download={}\n", target->segments()[1], name, target->params().get_or("download", "0"));

    // A target that starts with "//" is a path: as a URI reference it would have the host "evil.com".
    const auto evil = uripp::parse_origin_form("//evil.com/x");
    const auto misread = uripp::parse("//evil.com/x");
    if (!evil || !misread) {
        std::cout << "unexpected error: //evil.com/x does not parse\n";
        return 1;
    }
    std::string segments;
    for (const std::string_view segment : evil->segments()) {
        segments += std::format("[{}]", segment);
    }
    std::cout << std::format(
        "//evil.com/x: origin-form segments {}; parse would read the host {}\n", segments, misread->host());

    // The asterisk-form of OPTIONS is no origin-form: check for "*" before parsing.
    const auto asterisk = uripp::parse_origin_form("*");
    if (asterisk) {
        std::cout << "unexpected success\n";
        return 1;
    }
    std::cout << std::format("*: {}\n", make_error_code(asterisk.error()).message());

    // A Host field is an authority. HTTP forbids a userinfo, and the port must be checked by the rules of HTTP.
    for (const std::string_view field : {"example.com:8080", "[::1]:443", "user@example.com", "example.com:99999"}) {
        const auto host = uripp::parse_authority(field);
        if (!host) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(host.error()).message());
            return 1;
        }
        if (host->has_userinfo()) {
            std::cout << std::format("{:<18} rejected: a Host field has no userinfo\n", field);
            continue;
        }
        const auto port = host->port_number();
        if (!port) {
            std::cout << std::format("{:<18} rejected: {}\n", field, make_error_code(port.error()).message());
            continue;
        }
        std::cout << std::format("{:<18} host {} ({}), port {}, host and port {}\n", field, host->host_address(),
            host->host_kind() == uripp::host_kind::ipv6 ? "IPv6" : "name", port->value_or(80), host->host_and_port());
    }
    const auto invalid = uripp::parse_authority("example.com/x");
    if (invalid) {
        std::cout << "unexpected success\n";
        return 1;
    }
    std::cout << std::format("example.com/x: {}\n", make_error_code(invalid.error()).message());
    return 0;
}
