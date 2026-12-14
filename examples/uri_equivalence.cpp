// URI equivalence: compare two URIs character by character, after the syntax-based steps and after the scheme-based
// ones; keep URIs in a hash set where equivalent ones count once and a view finds them; and give a scheme of your own
// a default port.

#include "uripp.hpp"

#include <cstdint>
#include <format>
#include <iostream>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto a = uripp::parse("http://example.com/~smith");
    const auto b = uripp::parse("HTTP://Example.COM:80/%7Esmith");
    if (!a || !b) {
        std::cout << "unexpected error: a URI does not parse\n";
        return 1;
    }

    // The steps are the level: none of them is the character level.
    const bool character_level = uripp::normalized_equals(*a, *b, uripp::normalize_steps{});
    const bool syntax_based = uripp::normalized_equals(*a, *b, uripp::syntax_normalization);
    const bool scheme_based = uripp::normalized_equals(*a, *b, uripp::scheme_normalization);
    if (character_level || syntax_based || !scheme_based) {
        std::cout << "unexpected comparison\n";
        return 1;
    }
    std::cout << std::format(
        "character level: {}, syntax-based: {}, scheme-based: {}\n", character_level, syntax_based, scheme_based);

    // A set of the pages visited, where an equivalent URI is the same page.
    using hash = uripp::normalized_hash<uripp::scheme_normalization>;
    using equal_to = uripp::normalized_equal_to<uripp::scheme_normalization>;
    std::unordered_set<uripp::uri, hash, equal_to> visited;
    for (const std::string_view text :
        {"http://example.com", "HTTP://EXAMPLE.COM:80/", "http://example.com/./", "http://example.com/about"}) {
        auto page = uripp::uri::parse(text);
        if (!page) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(page.error()).message());
            return 1;
        }
        visited.insert(*std::move(page));
    }
    const auto link = uripp::parse("http://Example.com:/about");
    if (!link || visited.size() != 2 || !visited.contains(*link)) {
        std::cout << "unexpected set\n";
        return 1;
    }
    std::cout << std::format("{} pages visited; {} is one of them\n", visited.size(), link->text());

    // A scheme the built-in table does not know.
    uripp::scheme_table table = uripp::scheme_table::builtin();
    table.set("myapp", {.default_port = std::uint16_t{9000}, .empty_path_as_slash = true});
    const auto c = uripp::parse("myapp://host:9000");
    const auto d = uripp::parse("myapp://host/");
    if (!c || !d) {
        std::cout << "unexpected error: a URI does not parse\n";
        return 1;
    }
    const bool built_in = uripp::normalized_equals(*c, *d, uripp::scheme_normalization);
    const bool with_table = uripp::normalized_equals(*c, *d, uripp::scheme_normalization, table);
    if (built_in || !with_table) {
        std::cout << "unexpected comparison with the table\n";
        return 1;
    }
    std::cout << std::format(
        "{} and {}: built-in table {}, with myapp {}\n", c->text(), d->text(), built_in, with_table);
    return 0;
}
