// Query parameters: read and edit the query as a list of parameters under rules the caller chooses: the separators,
// what '+' means, and whether keys ignore case.

#include "uripp.hpp"

#include <cstddef>
#include <format>
#include <iostream>
#include <optional>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto uri = uripp::parse("https://example.com/search?q=uri+parsing&tag=c%2B%2B&tag=rfc3986&Lang=en&flag");
    if (!uri) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
        return 1;
    }

    // By default '&' separates parameters and '+' is a plain '+'.
    for (const uripp::param_view param : uri->params()) {
        std::cout << std::format("  key {:<6} value {:<14} decoded {}\n", param.key(),
            param.has_value() ? param.value() : "(none)", param.decoded_value());
    }

    // HTML form rules decode '+' as a space; keys may ignore case.
    const uripp::query_rules form{.plus_as_space = true, .case_insensitive_keys = true};
    const uripp::params_view params = uri->params(form);
    if (const auto q = params.find("q"); q != params.end()) {
        std::cout << std::format("q = \"{}\"\n", q->decoded_value());
    }
    if (const auto lang = params.find("lang"); lang != params.end()) {
        std::cout << std::format("lang = \"{}\"\n", lang->decoded_value());
    }
    for (const uripp::param_view tag : params.find_all("tag")) {
        std::cout << std::format("tag = \"{}\"\n", tag.decoded_value());
    }
    if (const auto flag = params.find("flag"); flag != params.end()) {
        std::cout << std::format("flag present, with a value: {}\n", flag->has_value());
    }

    // ';' is a separator only when the rules say so.
    const auto matrix = uripp::parse("qemu:///system?socket=/run/x;mode=ro");
    if (!matrix) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(matrix.error()).message());
        return 1;
    }
    std::cout << std::format("with '&' only: {} parameter, with ';' too: {} parameters\n", matrix->params().size(),
        matrix->params({.semicolon_separator = true}).size());

    // Taking all parameters at once has a limit, 10 000 by default.
    const auto all = uri->params({.max_params = 3}).to_vector();
    if (!all) {
        std::cout << std::format("to_vector with a limit of 3: {}\n", make_error_code(all.error()).message());
    }

    // Editing needs a uripp::uri; its params(rules) is then a params_ref, and each change rewrites only the query.
    // set keeps the first match where it is and removes the others; erase by key removes every match.
    uripp::uri search{*uri};
    uripp::params_ref edit = search.params(form);
    const auto tag = edit.set_decoded("tag", "c++ 26");
    if (!tag) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(tag.error()).message());
        return 1;
    }
    const auto page = edit.append_decoded("page", "2");
    if (!page) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(page.error()).message());
        return 1;
    }
    edit.erase("LANG");
    // An original form is validated: '&' would split the value into another parameter.
    const auto invalid = edit.set("q", "a&b");
    if (invalid) {
        std::cout << "unexpected success\n";
        return 1;
    }
    if (search.text() != "https://example.com/search?q=uri+parsing&tag=c%2B%2B+26&flag&page=2") {
        std::cout << std::format("unexpected text: {}\n", search);
        return 1;
    }
    std::cout << std::format(
        "edited: {}; set(\"q\", \"a&b\"): {}\n", search, make_error_code(invalid.error()).message());

    // Erasing the last parameters removes the query with its '?'.
    auto single = uripp::uri::parse("https://example.com/?a=1&a=2#top");
    if (!single) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(single.error()).message());
        return 1;
    }
    const std::size_t erased = single->params().erase("a");
    std::cout << std::format("erased {} parameters: {}\n", erased, *single);
    if (erased != 2 || single->text() != "https://example.com/#top") {
        std::cout << std::format("unexpected text: {}\n", *single);
        return 1;
    }

    // A group of parameters is appended in one edit; std::nullopt writes a key without '='.
    const auto appended = single->params().append({{"sort", "date"}, {"desc", std::nullopt}});
    if (!appended) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(appended.error()).message());
        return 1;
    }
    std::cout << std::format("group appended: {}\n", *single);
    if (single->text() != "https://example.com/?sort=date&desc#top") {
        std::cout << std::format("unexpected text: {}\n", *single);
        return 1;
    }
    return 0;
}
