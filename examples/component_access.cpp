// Component access: whether each component exists, its original form, which is a part of the text, and its decoded
// form, which is a new string; parts of the text that span several components; and the scheme compared ignoring case.

#include "uripp.hpp"

#include <cstdint>
#include <format>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace {

auto show(bool exists, std::string_view original) -> std::string {
    return exists ? std::format("\"{}\"", original) : std::string{"(none)"};
}

} // namespace

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto uri = uripp::parse("https://alice:p%40ss@example.com:8443/docs/a%20b%2Fc?q=x%26y#sec-2");
    if (!uri) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
        return 1;
    }
    std::cout << "scheme    " << show(uri->has_scheme(), uri->scheme()) << '\n';
    std::cout << "authority " << show(uri->has_authority(), uri->authority()) << '\n';
    std::cout << "userinfo  " << show(uri->has_userinfo(), uri->userinfo()) << ", decoded " << uri->decoded_userinfo()
              << '\n';
    std::cout << "user      " << show(uri->has_user(), uri->user()) << '\n';
    std::cout << "password  " << show(uri->has_password(), uri->password()) << ", decoded " << uri->decoded_password()
              << '\n';
    std::cout << "host      " << show(uri->has_host(), uri->host()) << '\n';
    std::cout << "port      " << show(uri->has_port(), uri->port()) << '\n';
    std::cout << "path      " << show(true, uri->path()) << ", decoded " << uri->decoded_path() << '\n';
    std::cout << "query     " << show(uri->has_query(), uri->query()) << ", decoded " << uri->decoded_query() << '\n';
    std::cout << "fragment  " << show(uri->has_fragment(), uri->fragment()) << '\n';

    // Parts of the text that span components, without copying. The origin includes the userinfo: it is not the
    // same-origin key of RFC 6454.
    std::cout << "target        " << uri->target() << '\n';
    std::cout << "host and port " << uri->host_and_port() << '\n';
    std::cout << "origin        " << uri->origin() << '\n';
    std::cout << "resource      " << uri->resource() << '\n';
    if (uri->target() != "/docs/a%20b%2Fc?q=x%26y") {
        std::cout << std::format("unexpected text: {}\n", uri->target());
        return 1;
    }

    // A scheme keeps its case in the text; has_scheme(name) ignores the case of ASCII letters.
    const auto upper = uripp::parse("HTTPS://example.com/");
    if (!upper) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(upper.error()).message());
        return 1;
    }
    std::cout << std::format("{}: scheme {}, https {}, http {}\n", upper->text(), upper->scheme(),
        upper->has_scheme("https"), upper->has_scheme("http"));

    // The decoded path cannot tell '/' from "%2F", nor the decoded query '&' from "%26": decode segment by segment
    // (segments().decoded()) or parameter by parameter (params()) when the difference matters.

    // An empty component exists; a missing one does not.
    for (const std::string_view text : {"http://example.com/?", "http://example.com/", "file:///etc/hosts"}) {
        const auto other = uripp::parse(text);
        if (!other) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(other.error()).message());
            return 1;
        }
        std::cout << std::format("{:<22} query {:<7} authority {}\n", text, show(other->has_query(), other->query()),
            show(other->has_authority(), other->authority()));
    }

    // The port number is a result of an optional: an error above 65535, nothing for a missing or empty port.
    for (const std::string_view text : {"http://h:0080/", "http://h/", "http://h:65536/"}) {
        const auto other = uripp::parse(text);
        if (!other) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(other.error()).message());
            return 1;
        }
        const uripp::result<std::optional<std::uint16_t>> number = other->port_number();
        if (!number) {
            std::cout << std::format("{:<16} {}; the port is still \"{}\"\n", text,
                make_error_code(number.error()).message(), other->port());
        } else if (*number) {
            std::cout << std::format("{:<16} port number {}\n", text, **number);
        } else {
            std::cout << std::format("{:<16} no port number\n", text);
        }
    }
    return 0;
}
