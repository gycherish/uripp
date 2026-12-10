// URI reference parsing: parse text into a view against one of the four grammars, tell a URI from the three kinds
// of relative reference, and read the error and its description when the text does not parse.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

namespace {

auto kind_name(uripp::reference_kind kind) -> std::string_view {
    switch (kind) {
    case uripp::reference_kind::uri:
        return "URI";
    case uripp::reference_kind::network_path:
        return "network-path reference";
    case uripp::reference_kind::absolute_path:
        return "absolute-path reference";
    case uripp::reference_kind::relative_path:
        return "relative-path reference";
    }
    return "";
}

} // namespace

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    // The default grammar is URI-reference: a URI or a relative reference.
    for (const std::string_view text :
        {"https://example.com/a?b#c", "//cdn.example.com/lib.js", "/api/v1", "../up", ""}) {
        const uripp::result<uripp::uri_view> uri = uripp::parse(text);
        if (!uri) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
            return 1;
        }
        std::cout << std::format("{:<28} {}\n", std::format("\"{}\"", uri->text()), kind_name(uri->reference_kind()));
    }

    // The other grammars require a scheme, forbid a fragment, or forbid a scheme.
    const auto absolute = uripp::parse("https://example.com/#top", uripp::grammar::absolute_uri);
    if (!absolute) {
        // The error converts to a std::error_code, whose message() is its description.
        const std::error_code ec = absolute.error();
        std::cout << std::format("absolute URI: {}\n", ec.message());
    }
    const auto relative = uripp::parse("mailto:a@example.org", uripp::grammar::relative_ref);
    if (!relative && relative.error() == uripp::error::scheme_not_allowed) {
        std::cout << std::format("relative reference: {}\n", make_error_code(relative.error()).message());
    }

    // The first offending byte from the left decides the error; nothing is corrected, not even surrounding spaces.
    for (const std::string_view text : {"http://exa mple.com/", "http://h/%zz", "http://[::1/", "1a:b"}) {
        const auto uri = uripp::parse(text);
        if (uri) {
            std::cout << "unexpected success\n";
            return 1;
        }
        std::cout << std::format("\"{}\": {}\n", text, make_error_code(uri.error()).message());
    }

    // A view refers to the text it parsed, so the text must outlive it. Parsing a temporary std::string does not
    // compile: uripp::parse(std::string{"http://h/"}) is a deleted overload.
    const std::string owned = "http://example.com/owned";
    const auto view = uripp::parse(owned);
    if (!view) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(view.error()).message());
        return 1;
    }
    if (view->text().data() != owned.data()) {
        std::cout << "unexpected copy of the text\n";
        return 1;
    }
    std::cout << std::format("the view of \"{}\" refers to the string, without a copy\n", owned);

    // The input length is limited by the parse options, 8 000 000 bytes by default.
    const auto limited = uripp::parse("http://example.com/", uripp::grammar::uri_reference, {.max_input_length = 10});
    if (!limited) {
        std::cout << std::format("with a 10-byte limit: {}\n", make_error_code(limited.error()).message());
    }
    return 0;
}
