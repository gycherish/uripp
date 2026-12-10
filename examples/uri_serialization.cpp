// URI serialization: the text of a URI is the text it was parsed from; it goes to output streams and std::format,
// and a display text without the password is there for logs.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <sstream>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    constexpr std::string_view input = "HTTPS://alice:s3cret@Example.COM/%7Einbox";
    const auto uri = uripp::parse(input);
    if (!uri) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
        return 1;
    }

    // The text is the input byte for byte: no normalization of case or percent-encoding.
    std::cout << std::format("text:         {} (same as the input: {})\n", uri->text(), uri->text() == input);

    // Streams and std::format write the whole text; std::format takes the format specification of a string.
    std::ostringstream os;
    os << *uri;
    std::cout << "stream:       " << os.str() << '\n';
    std::cout << std::format("format:       [{:>45}]\n", *uri);

    // For logs, the display text drops the password and the ':' before it.
    std::cout << "display text: " << uri->display_text() << '\n';

    const auto again = uripp::parse(uri->text());
    if (!again) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(again.error()).message());
        return 1;
    }
    if (*again != *uri || again->host() != uri->host()) {
        std::cout << std::format("unexpected text: {}\n", *again);
        return 1;
    }
    std::cout << "the text parses back into the same URI\n";
    return 0;
}
