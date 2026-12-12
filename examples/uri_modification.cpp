// URI modification: build a URI from nothing, then change, clear and remove its components. Each change validates
// or encodes what it is given, and the text always parses back into the components it was given.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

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

    // An address as text: IPv6 gets its brackets and keeps its form, IPv4 is set as it is, anything else is a host
    // name, even text that looks like IPvFuture.
    for (const std::string_view address : {"2001:DB8::1", "192.0.2.1", "v2.example.com"}) {
        const uripp::result<void> set = parsed->set_host_address(address);
        if (!set) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(set.error()).message());
            return 1;
        }
        std::cout << std::format("host address {:<15} {} ({})\n", address, *parsed,
            parsed->host_kind() == uripp::host_kind::name ? "a name" : "an IP address");
    }

    // A group of segments is assembled once; decoded forms are encoded.
    const std::vector<std::string> segments{"docs", "a b", "c/d"};
    const uripp::result<void> assigned = parsed->segments().assign_decoded(segments);
    if (!assigned) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(assigned.error()).message());
        return 1;
    }
    std::cout << std::format("segments assigned: {}\n", *parsed);

    // Without its scheme and authority, a path that starts with "//" keeps "/." in front, so that it is not read as
    // an authority.
    const uripp::result<void> double_slash = parsed->set_path("//evil.com/x");
    if (!double_slash) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(double_slash.error()).message());
        return 1;
    }
    parsed->remove_origin();
    std::cout << std::format("origin removed:   {}\n", *parsed);
    if (parsed->text() != "/.//evil.com/x?q#f" || parsed->has_authority()) {
        std::cout << std::format("unexpected text: {}\n", *parsed);
        return 1;
    }

    // A request target in origin-form becomes a value the same way.
    const uripp::result<uripp::origin_form_view> target = uripp::parse_origin_form("//evil.com/x?q");
    if (!target) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(target.error()).message());
        return 1;
    }
    const uripp::result<uripp::uri> from_target = uripp::uri::from_origin_form(*target);
    if (!from_target) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(from_target.error()).message());
        return 1;
    }
    std::cout << std::format("from origin-form: {} (path {})\n", *from_target, from_target->path());
    if (from_target->text() != "/.//evil.com/x?q") {
        std::cout << std::format("unexpected text: {}\n", *from_target);
        return 1;
    }
    return 0;
}
