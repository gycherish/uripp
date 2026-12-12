// Percent-encoding: encode bytes for one component with its character set, decode text, also into a buffer of the
// caller, compare a decoded form without decoding, and validate text against a character set.

#include "uripp.hpp"

#include <array>
#include <cstddef>
#include <format>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    // Each component has its own set of bytes that need no encoding; '%' is always encoded. Encoding never fails.
    const std::string segment = uripp::encode("a b/c?d%", uripp::segment_chars);
    const std::string path = uripp::encode("a b/c?d%", uripp::path_chars);
    std::cout << std::format("as a segment: {}\nas a path:    {}\n", segment, path);

    // HTML form encoding writes a space as '+', and '+' itself as "%2B".
    const std::string form = uripp::encode("rock & roll +1", uripp::param_chars, {.space_as_plus = true});
    std::cout << std::format("form value:   {}\n", form);

    // Character sets combine with |, also in constant expressions.
    constexpr uripp::charset keep = uripp::unreserved_chars | uripp::charset{"/"};
    std::cout << std::format("custom set:   {}\n", uripp::encode("dir/file name.txt", keep));

    // Decoding decodes each "%XX" once; '+' stays '+' unless the options say otherwise.
    for (const std::string_view text : {"a%2Fb+c", "%2541"}) {
        const uripp::result<std::string> plain = uripp::decode(text);
        if (!plain) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(plain.error()).message());
            return 1;
        }
        std::cout << std::format("decode {:<8} -> {}\n", text, *plain);
    }
    const uripp::result<std::string> spaced = uripp::decode("a%2Fb+c", {.plus_as_space = true});
    if (!spaced) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(spaced.error()).message());
        return 1;
    }
    std::cout << std::format("decode {:<8} -> {} (plus as space)\n", "a%2Fb+c", *spaced);
    const uripp::result<std::string> invalid = uripp::decode("100%");
    if (!invalid) {
        std::cout << std::format("decode 100%: {}\n", make_error_code(invalid.error()).message());
    }

    // Decoding into the caller's buffer allocates nothing, and a buffer as long as the text always suffices. A buffer
    // that is too short is left as it was.
    std::array<char, 32> buffer{};
    const std::string_view raw = "report%202026%2Fq4";
    const uripp::result<std::size_t> written = uripp::decode(buffer, raw);
    if (!written) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(written.error()).message());
        return 1;
    }
    std::cout << std::format("decode {} into a buffer -> {}\n", raw, std::string_view{buffer.data(), *written});
    const uripp::result<std::size_t> cramped = uripp::decode(std::span{buffer}.first(4), raw);
    if (cramped) {
        std::cout << "unexpected success\n";
        return 1;
    }
    std::cout << std::format("decode {} into 4 bytes: {}\n", raw, make_error_code(cramped.error()).message());

    // The buffer may be the text itself: the decoded bytes come first.
    std::string in_place = "a%20b%2Fc";
    const uripp::result<std::size_t> kept = uripp::decode(in_place, std::string_view{in_place});
    if (!kept) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(kept.error()).message());
        return 1;
    }
    in_place.resize(*kept);
    if (in_place != "a b/c") {
        std::cout << std::format("unexpected text: {}\n", in_place);
        return 1;
    }
    std::cout << std::format("decode a%20b%2Fc in place -> {}\n", in_place);

    // A router matches a raw path segment against a literal without decoding it; text with an invalid '%' matches
    // nothing.
    for (const std::string_view raw_segment : {"users", "%55sers", "u%73ers", "us%zzers"}) {
        std::cout << std::format("{:<8} equals users: {:<5} ignoring case: {}\n", raw_segment,
            uripp::decoded_equals(raw_segment, "users"), uripp::decoded_iequals(raw_segment, "users"));
    }

    // The first byte that is neither in the set nor a valid "%XX" decides the error of validation.
    const uripp::result<void> checked = uripp::validate("a%2Fb?c", uripp::path_chars);
    if (!checked) {
        std::cout << std::format("validate a%2Fb?c as a path: {}\n", make_error_code(checked.error()).message());
    }
    return 0;
}
