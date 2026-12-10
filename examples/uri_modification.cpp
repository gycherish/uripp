// URI modification: build a URI from nothing, then change, clear and remove its components. Each change validates
// or encodes what it is given, and the text always parses back into the components it was given.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    // A change that can fail returns a result; and_then runs the next change only after a success.
    uripp::uri uri;
    const uripp::result<void> built =
        uri.set_host("example.com")
            .and_then([&uri]() -> uripp::result<void> { return uri.set_scheme("https"); })
            .and_then([&uri]() -> uripp::result<void> { return uri.set_decoded_path("a b/c"); })
            .and_then([&uri]() -> uripp::result<void> { return uri.set_decoded_query("x=1 2"); })
            .and_then([&uri]() -> uripp::result<void> { return uri.set_port_number(8443); });
    if (!built) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(built.error()).message());
        return 1;
    }
    // After an authority, the path gets the '/' it needs; decoded forms are percent-encoded.
    std::cout << std::format("built:            {}\n", uri);

    // A decoded user may hold ':', which is encoded so that it does not start a password.
    const uripp::result<void> user = uri.set_decoded_user("a:b");
    if (!user) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(user.error()).message());
        return 1;
    }
    std::cout << std::format("with a user:      {}\n", uri);

    // Without an authority, a path that starts with "//" gets "/." in front, so that it is not read as one.
    uri.remove_authority();
    const uripp::result<void> path = uri.set_path("//x");
    if (!path) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(path.error()).message());
        return 1;
    }
    std::cout << std::format("no authority:     {} (path {})\n", uri, uri.path());

    // An original form is validated, not escaped: a space is not allowed in a query, and the URI stays as it was.
    const uripp::result<void> invalid = uri.set_query("a b");
    if (invalid) {
        std::cout << "unexpected success\n";
        return 1;
    }
    if (uri.text() != "https:/.//x?x=1%202") {
        std::cout << std::format("unexpected text: {}\n", uri);
        return 1;
    }
    std::cout << std::format("set_query(\"a b\"): {}\n", make_error_code(invalid.error()).message());

    // An empty query or fragment is not a missing one.
    const uripp::result<void> query = uri.set_query("");
    if (!query) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(query.error()).message());
        return 1;
    }
    const uripp::result<void> fragment = uri.set_fragment("");
    if (!fragment) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(fragment.error()).message());
        return 1;
    }
    std::cout << std::format("empty query and fragment: {}\n", uri);
    uri.remove_query();
    uri.remove_fragment();
    std::cout << std::format("both removed:     {}\n", uri);

    // A value is parsed from text with uri::parse, or copied from a view; it owns its text.
    auto parsed = uripp::uri::parse("http://user:pw@h:80/p?q#f");
    if (!parsed) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(parsed.error()).message());
        return 1;
    }
    parsed->remove_password();
    parsed->remove_port();
    const uripp::result<void> host =
        parsed->set_host_ipv6(uripp::ipv6_address{{0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}});
    if (!host) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(host.error()).message());
        return 1;
    }
    std::cout << std::format("parsed and changed: {}\n", *parsed);
    if (parsed->text() != "http://user@[2001:db8::1]/p?q#f") {
        std::cout << std::format("unexpected text: {}\n", *parsed);
        return 1;
    }
    return 0;
}
