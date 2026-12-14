// URI normalization: apply the syntax-based and the scheme-based steps of RFC 3986, pick single steps, and normalize a
// value in place; see "%2E%2E" decoded and then removed as a dot segment.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto link = uripp::parse("HTTP://User@Example.COM:80/a/./b/../%7Esmith/%2e%2E/x?Q=%7e#F");
    if (!link) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(link.error()).message());
        return 1;
    }

    // The presets. The case of the userinfo, the query and the fragment is kept; "%7E" is "~", and "%2e%2E" is "..",
    // which then goes with the segment before it.
    struct run {
        std::string_view name;
        uripp::normalize_steps steps;
        std::string_view expected;
    };
    for (const run r : {run{.name = "syntax-based",
                            .steps = uripp::syntax_normalization,
                            .expected = "http://User@example.com:80/a/x?Q=~#F"},
             run{.name = "scheme-based",
                 .steps = uripp::scheme_normalization,
                 .expected = "http://User@example.com/a/x?Q=~#F"},
             run{.name = "case only",
                 .steps = {.lowercase_scheme = true, .lowercase_host = true},
                 .expected = "http://User@example.com:80/a/./b/../%7Esmith/%2e%2E/x?Q=%7e#F"},
             run{.name = "dot segments only",
                 .steps = {.remove_dot_segments = true},
                 .expected = "HTTP://User@Example.COM:80/a/%7Esmith/%2e%2E/x?Q=%7e#F"}}) {
        const auto normal = uripp::normalize(*link, r.steps);
        if (!normal) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(normal.error()).message());
            return 1;
        }
        if (normal->text() != r.expected) {
            std::cout << std::format("unexpected text: {}\n", normal->text());
            return 1;
        }
        std::cout << std::format("{:<18} {}\n", r.name, normal->text());
    }

    // In place: the value keeps its buffer when the normalized text fits, and an IPv6 host gets its RFC 5952 text.
    auto value = uripp::uri::parse("https://[2001:DB8:0:0::1]:443");
    if (!value) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(value.error()).message());
        return 1;
    }
    if (const auto done = uripp::normalize_in_place(*value, uripp::scheme_normalization); !done) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(done.error()).message());
        return 1;
    }
    if (value->text() != "https://[2001:db8::1]/") {
        std::cout << std::format("unexpected text: {}\n", value->text());
        return 1;
    }
    std::cout << std::format("{:<18} {}\n", "in place", value->text());
    return 0;
}
