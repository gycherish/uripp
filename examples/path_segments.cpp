// Path segments: split the path at '/', and read each segment in its original and decoded forms.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    const auto uri = uripp::parse("https://example.com/files/a%2Fb/report%20v2.pdf");
    if (!uri) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
        return 1;
    }
    const uripp::segments_view segments = uri->segments();
    std::cout << std::format("{}: absolute {}, {} segments\n", uri->path(), segments.is_absolute(), segments.size());

    // The decoded segments pair up with the original ones; "a%2Fb" is one segment whose decoded form holds '/'.
    auto decoded = segments.decoded();
    auto decoded_it = decoded.begin();
    for (const std::string_view segment : segments) {
        std::cout << std::format("  {:<16} decoded {}\n", segment, *decoded_it);
        ++decoded_it;
    }
    std::cout << std::format("segment 2 is {}\n", segments[2]);

    // A leading '/' starts no segment; empty segments count.
    for (const std::string_view path : {"", "/", "/a/b/", "a//b"}) {
        const auto other = uripp::parse(path);
        if (!other) {
            return 1;
        }
        std::string list;
        for (const std::string_view segment : other->segments()) {
            list += std::format("[{}]", segment);
        }
        std::cout << std::format(
            "{:<8} absolute {:<5} segments {}\n", std::format("\"{}\"", path), other->segments().is_absolute(), list);
    }
    return 0;
}
