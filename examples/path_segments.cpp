// Path segments: split the path at '/', read each segment in its original and decoded forms, and edit them.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <iterator>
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

    // Editing needs a uripp::uri, which owns its text; its segments() is then a segments_ref, and each change rewrites
    // only the path. Decoded forms are percent-encoded; original forms are validated.
    uripp::uri file{*uri};
    uripp::segments_ref edit = file.segments();
    edit.pop_back();
    if (!edit.push_back_decoded("report v3.pdf") || !edit.replace_decoded(std::ranges::next(edit.begin()), "a/c")) {
        return 1;
    }
    const uripp::result<void> invalid = edit.push_back("a b");
    if (invalid || file.text() != "https://example.com/files/a%2Fc/report%20v3.pdf") {
        return 1;
    }
    std::cout << std::format("edited: {}; push_back(\"a b\"): {}\n", file, make_error_code(invalid.error()).message());

    // A relative path whose first segment would hold ':' gets "./" in front, so that the segment is not read as a
    // scheme; the '.' is a segment, and the returned iterator points past it.
    auto relative = uripp::uri::parse("a/b:c");
    if (!relative) {
        return 1;
    }
    uripp::segments_ref relative_segments = relative->segments();
    const auto next = relative_segments.erase(relative_segments.begin());
    std::cout << std::format("\"a/b:c\" without its first segment: {}, next segment {}\n", *relative, *next);
    return relative->text() == "./b:c" && *next == "b:c" ? 0 : 1;
}
