// Reference resolution: resolve links found in a page against the page's URI by the strict algorithm of RFC 3986,
// which removes dot segments and normalizes nothing else; see what a reference with its own authority keeps of the
// base; and see why a result can get "/." before its path.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto page = uripp::parse("https://alice@example.com/docs/guide/intro.html?lang=en#top");
    if (!page) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(page.error()).message());
        return 1;
    }

    // The fragment of the base never reaches a result. A reference with an authority takes all of it, so the userinfo
    // of the base is gone; "%2E%2E" is no dot segment.
    struct link {
        std::string_view reference;
        std::string_view expected;
    };
    for (const link l : {link{.reference = "setup.html", .expected = "https://alice@example.com/docs/guide/setup.html"},
             link{.reference = "../api/../faq.html#q3", .expected = "https://alice@example.com/docs/faq.html#q3"},
             link{.reference = "?lang=fr", .expected = "https://alice@example.com/docs/guide/intro.html?lang=fr"},
             link{.reference = "", .expected = "https://alice@example.com/docs/guide/intro.html?lang=en"},
             link{.reference = "//cdn.example.com/a.css", .expected = "https://cdn.example.com/a.css"},
             link{.reference = "%2E%2E/x", .expected = "https://alice@example.com/docs/guide/%2E%2E/x"},
             link{.reference = "mailto:help@example.com", .expected = "mailto:help@example.com"}}) {
        const auto reference = uripp::parse(l.reference);
        if (!reference) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(reference.error()).message());
            return 1;
        }
        const auto target = uripp::resolve(*page, *reference);
        if (!target) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(target.error()).message());
            return 1;
        }
        if (target->text() != l.expected) {
            std::cout << std::format("unexpected text: {}\n", target->text());
            return 1;
        }
        std::cout << std::format("{:<26} -> {}\n", l.reference.empty() ? "(empty)" : l.reference, target->text());
    }

    // Without an authority, a path that starts with "//" would read as one; "/." keeps it a path.
    const auto base = uripp::parse("foo:/a/b");
    const auto up = uripp::parse("..//c");
    if (!base || !up) {
        std::cout << "unexpected error: the base or the reference does not parse\n";
        return 1;
    }
    const auto kept = uripp::resolve(*base, *up);
    if (!kept) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(kept.error()).message());
        return 1;
    }
    if (kept->text() != "foo:/.//c" || kept->has_authority()) {
        std::cout << std::format("unexpected text: {}\n", kept->text());
        return 1;
    }
    std::cout << std::format("..//c against foo:/a/b    -> {}, path {}\n", kept->text(), kept->path());

    // The base must have a scheme.
    const auto relative = uripp::parse("/docs/");
    if (!relative) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(relative.error()).message());
        return 1;
    }
    const auto failed = uripp::resolve(*relative, *up);
    if (failed) {
        std::cout << "unexpected success\n";
        return 1;
    }
    std::cout << std::format("against /docs/: {}\n", make_error_code(failed.error()).message());
    return 0;
}
