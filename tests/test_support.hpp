#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <optional>
#include <ostream>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

// A type compared in several test files gets its only PrintTo here: definitions in two files would break the ODR.

namespace uripp {

inline auto PrintTo(error e, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << "error(" << static_cast<int>(e) << ": " << make_error_code(e).message() << ")";
}

template <class T>
auto PrintTo(const std::expected<T, error>& r, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    if (!r) {
        PrintTo(r.error(), os);
    } else if constexpr (std::is_void_v<T>) {
        *os << "success";
    } else {
        *os << ::testing::PrintToString(*r);
    }
}

inline auto PrintTo(host_kind kind, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    constexpr std::array<std::string_view, 5> names{"none", "name", "ipv4", "ipv6", "ipvfuture"};
    *os << "host_kind::" << names.at(static_cast<std::size_t>(kind));
}

inline auto PrintTo(reference_kind kind, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    constexpr std::array<std::string_view, 4> names{"uri", "network_path", "absolute_path", "relative_path"};
    *os << "reference_kind::" << names.at(static_cast<std::size_t>(kind));
}

inline auto PrintTo(const ipv4_address& address, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << address.to_string();
}

inline auto PrintTo(const ipv6_address& address, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << address.to_string();
}

/// The steps as nine digits, the first step first.
inline auto PrintTo(const normalize_steps& steps, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    for (const bool step : {steps.lowercase_scheme, steps.decode_unreserved, steps.uppercase_percent_encoding,
             steps.lowercase_host, steps.canonical_ipv6, steps.remove_dot_segments, steps.empty_path_as_slash,
             steps.remove_empty_port, steps.remove_default_port}) {
        *os << (step ? '1' : '0');
    }
}

} // namespace uripp

namespace uripp::detail {

inline auto PrintTo(const text_range& r, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << "[" << r.begin << ", " << r.end << ")";
}

} // namespace uripp::detail

namespace uripp_test {

/// The error of a result, or nothing when it holds a value, so that one EXPECT_EQ checks both and prints either.
template <class T> auto error_of(const uripp::result<T>& r) -> std::optional<uripp::error> {
    if (r) {
        return std::nullopt;
    }
    return r.error();
}

inline auto all_bytes() -> std::string {
    std::string bytes(256, '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>(i);
    }
    return bytes;
}

inline auto members(const uripp::charset& set) -> std::string {
    std::string result;
    for (const char c : all_bytes()) {
        if (set.contains(c)) {
            result.push_back(c);
        }
    }
    return result;
}

inline auto sorted_set(std::string_view chars) -> std::string {
    std::string result;
    for (const char c : all_bytes()) {
        if (chars.find(c) != std::string_view::npos) {
            result.push_back(c);
        }
    }
    return result;
}

inline constexpr std::string_view alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
inline constexpr std::string_view digit = "0123456789";
inline constexpr std::string_view sub_delims = "!$&'()*+,;=";

inline auto unreserved() -> std::string { return std::string{alpha} + std::string{digit} + "-._~"; }

/// The bytes that no component allows. '%' is not among them: it starts a percent-encoding.
inline auto never_allowed() -> std::string {
    std::string bytes = "\"<>\\^`{|}";
    for (int b = 0; b <= 0x20; ++b) {
        bytes.push_back(static_cast<char>(b));
    }
    for (int b = 0x7F; b <= 0xFF; ++b) {
        bytes.push_back(static_cast<char>(b));
    }
    return bytes;
}

inline auto forbidden_in_decoded_host() -> std::string {
    std::string bytes = "/\\?#@:[]%";
    for (int b = 0; b <= 0x20; ++b) {
        bytes.push_back(static_cast<char>(b));
    }
    bytes.push_back('\x7F');
    return bytes;
}

inline auto percent_encoded(char c, bool upper) -> std::string {
    const std::string_view digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    const auto b = static_cast<unsigned char>(c);
    return std::string{'%', digits[b / 16], digits[b % 16]};
}

inline auto from_groups(const std::array<std::uint16_t, 8>& groups) -> uripp::ipv6_address {
    std::array<std::uint8_t, 16> bytes{};
    for (std::size_t i = 0; i < groups.size(); ++i) {
        bytes[2 * i] = static_cast<std::uint8_t>(groups[i] >> 8U);
        bytes[(2 * i) + 1] = static_cast<std::uint8_t>(groups[i]);
    }
    return uripp::ipv6_address{bytes};
}

/// Every text of 0 to `longest` bytes over `alphabet`, shorter ones first.
inline auto all_texts(std::string_view alphabet, std::size_t longest) -> std::vector<std::string> {
    std::vector<std::string> texts{""};
    std::size_t begin = 0;
    for (std::size_t length = 1; length <= longest; ++length) {
        const std::size_t end = texts.size();
        for (std::size_t i = begin; i < end; ++i) {
            for (const char c : alphabet) {
                texts.push_back(texts[i] + c);
            }
        }
        begin = end;
    }
    return texts;
}

/// Every text of up to 5 bytes over an alphabet that forms valid and invalid "%XX", with hexadecimal letters of both
/// cases and '+'.
inline auto percent_texts() -> std::vector<std::string> { return all_texts("%2aF+", 5); }

/// `count` texts of 1 to `max_tokens` tokens drawn at random.
inline auto random_texts(const std::vector<std::string>& tokens, std::size_t max_tokens, std::size_t count)
    -> std::vector<std::string> {
    std::mt19937 engine{20261208}; // NOLINT(bugprone-random-generator-seed): the same texts on every run
    std::uniform_int_distribution<std::size_t> token_count{1, max_tokens};
    std::uniform_int_distribution<std::size_t> token{0, tokens.size() - 1};
    std::vector<std::string> texts;
    for (std::size_t i = 0; i < count; ++i) {
        std::string text;
        for (std::size_t n = token_count(engine); n > 0; --n) {
            text += tokens[token(engine)];
        }
        texts.push_back(std::move(text));
    }
    return texts;
}

/// Texts over the bytes that matter to a path and a query: all short ones, and longer ones of random tokens.
inline auto path_and_query_texts() -> std::vector<std::string> {
    std::vector<std::string> texts = all_texts("/a?#%2&=;+A[", 4);
    const std::vector<std::string> tokens{"/", "//", "a", "A", ":", "@", "?", "#", "%41", "%61", "%2F", "%2", "%zz",
        "&", ";", "=", "+", " ", "[", "x=1", "%3D", "%26"};
    for (std::string& text : random_texts(tokens, 10, 3000)) {
        texts.push_back(std::move(text));
    }
    return texts;
}

/// The bytes of a caller's buffer, to compare them as text.
constexpr auto text_of(std::span<const char> buffer) -> std::string_view { return {buffer.data(), buffer.size()}; }

/// The elements of `range` from the last to the first, by --it from end(). It takes size() steps, which the views count
/// forwards, and must then be at begin(), so a wrong step fails rather than loops.
template <class Range> auto walked_backward(const Range& range) -> std::vector<std::ranges::range_value_t<Range>> {
    std::vector<std::ranges::range_value_t<Range>> elements;
    auto it = range.end();
    for (auto steps = std::ranges::distance(range); steps > 0; --steps) {
        --it;
        elements.push_back(*it);
    }
    EXPECT_TRUE(it == range.begin());
    return elements;
}

/// Whether `T` has the member that `use` names in its return type, as `[](const auto& v) -> decltype(v.scheme()) {}`:
/// the generic lambda is invocable with a `const T&` exactly when the member exists, and its body is never compiled.
template <class T, class Use> constexpr auto has_member(Use /*use*/) -> bool {
    return std::is_invocable_v<Use, const T&>;
}

using uripp::detail::component;

inline constexpr std::array<component, uripp::detail::component_count> all_components{component::scheme,
    component::authority, component::userinfo, component::user, component::password, component::host, component::port,
    component::path, component::query, component::fragment};

/// The offset table of text that must parse; the empty table when it does not.
inline auto parsed_offsets(std::string_view text) -> uripp::detail::offset_table {
    const uripp::result<uripp::detail::offset_table> table = uripp::detail::parse_offsets(text);
    EXPECT_TRUE(table.has_value()) << text << ": " << ::testing::PrintToString(error_of(table));
    return table.value_or(uripp::detail::offset_table{});
}

/// The ends e1 to e7 of the parts P1 to P7 of an offset table, recovered from the ranges of the components.
inline auto ends_of(const uripp::detail::offset_table& table, std::size_t size) -> std::array<std::size_t, 7> {
    const auto range = [&](component c) -> uripp::detail::text_range { return table.range(c, size); };
    return {
        table.has(component::scheme, size) ? range(component::scheme).end + 1 : 0,
        table.has(component::user, size) ? range(component::user).end : range(component::user).begin,
        range(component::host).begin,
        range(component::host).end,
        range(component::path).begin,
        range(component::path).end,
        table.has(component::fragment, size) ? range(component::fragment).begin - 1 : range(component::fragment).begin,
    };
}

/// The four facts of a path head as "esdc", with '-' for each that does not hold.
inline auto head_facts(const uripp::detail::path_head& head) -> std::string {
    return std::string{head.empty ? "e" : "-"} + (head.starts_with_slash ? "s" : "-") +
        (head.starts_with_double_slash ? "d" : "-") + (head.colon_in_first_segment ? "c" : "-");
}

/// Calls to the global operator new (replaced in allocation_count_test.cpp), and those of 32 bytes or more: MSVC's
/// debug library allocates a small proxy per container, so only the large ones are text buffers.
auto allocation_count() noexcept -> std::size_t;
auto large_allocation_count() noexcept -> std::size_t;

/// Makes the next call to the global operator new of 32 bytes or more throw std::bad_alloc, or abort when exceptions
/// are off. The small ones are left alone: MSVC's debug library allocates its proxy in noexcept constructors.
auto fail_next_large_allocation() noexcept -> void;

class allocations_since {
public:
    allocations_since() noexcept : m_all{allocation_count()}, m_large{large_allocation_count()} {}

    [[nodiscard]] auto all() const noexcept -> std::size_t { return allocation_count() - m_all; }

    [[nodiscard]] auto large() const noexcept -> std::size_t { return large_allocation_count() - m_large; }

private:
    std::size_t m_all{};
    std::size_t m_large{};
};

/// The view of text that must parse; the empty view when it does not.
inline auto view_of(std::string_view text) -> uripp::uri_view {
    const uripp::result<uripp::uri_view> view = uripp::parse(text);
    EXPECT_TRUE(view.has_value()) << text << ": " << ::testing::PrintToString(error_of(view));
    return view.value_or(uripp::uri_view{});
}

using port_result = uripp::result<std::optional<std::uint16_t>>;

inline auto port_value(std::uint16_t value) -> port_result { return std::optional<std::uint16_t>{value}; }

/// Whether the offset table of a URI value is the one its text parses to: the invariant of a value.
inline auto consistent(const uripp::uri& value) -> bool {
    const auto parsed = uripp::detail::parse_offsets(value.text());
    return parsed.has_value() && *parsed == uripp::detail::access::offsets_of(value);
}

/// The value of `text` as uri::parse gives it, whose capacity is about its length.
inline auto tight(std::string_view text) -> uripp::uri {
    auto parsed = uripp::uri::parse(text);
    EXPECT_TRUE(parsed.has_value()) << text;
    return parsed ? std::move(*parsed) : uripp::uri{};
}

/// The value of `text` with at least 64 bytes of capacity to spare: lengthened, then shortened back.
inline auto spare(std::string_view text) -> uripp::uri {
    uripp::uri value = tight(text);
    const bool had_fragment = value.has_fragment();
    const std::string fragment{value.fragment()};
    EXPECT_TRUE(value.set_fragment(std::string(text.size() + 64, 'f')).has_value());
    if (had_fragment) {
        EXPECT_TRUE(value.set_fragment(fragment).has_value());
    } else {
        value.remove_fragment();
    }
    EXPECT_EQ(value.text(), text);
    return value;
}

/// What a change of a URI value leaves: the text, the error, the index of the element that a returned iterator points
/// to (the size for end()), and a returned count.
struct outcome {
    std::string text{};
    std::optional<uripp::error> failed{};
    std::optional<std::size_t> at{};
    std::optional<std::size_t> count{};

    friend auto operator==(const outcome& a, const outcome& b) -> bool = default;

    friend auto operator<<(std::ostream& os, const outcome& o) -> std::ostream& {
        os << '"' << o.text << '"';
        if (o.failed) {
            os << ' ';
            uripp::PrintTo(*o.failed, &os);
        }
        if (o.at) {
            os << " at " << *o.at;
        }
        if (o.count) {
            os << " count " << *o.count;
        }
        return os;
    }
};

inline auto ok(std::string text) -> outcome { return outcome{.text = std::move(text)}; }

inline auto ok_at(std::string text, std::size_t index) -> outcome {
    return outcome{.text = std::move(text), .at = index};
}

inline auto erased(std::string text, std::size_t count) -> outcome {
    return outcome{.text = std::move(text), .count = count};
}

inline auto rejected(std::string text, uripp::error e) -> outcome {
    return outcome{.text = std::move(text), .failed = e};
}

/// The position of `it` in `range`; the size of the range when `it` is not in it, rather than a walk past its end.
template <class Range, class Iterator> auto index_of(const Range& range, const Iterator& it) -> std::size_t {
    std::size_t i = 0;
    for (auto x = range.begin(); x != it && x != range.end(); ++x) {
        ++i;
    }
    return i;
}

template <class Range> auto nth(const Range& range, std::size_t i) -> std::ranges::iterator_t<const Range> {
    return std::next(range.begin(), static_cast<std::ranges::range_difference_t<const Range>>(i));
}

/// Runs `change` on `value`, and gives its error, or nothing. The value must keep its invariant, and stay unchanged
/// on failure.
template <class Change> auto run_change(uripp::uri& value, const Change& change) -> std::optional<uripp::error> {
    const uripp::uri before = value;
    std::optional<uripp::error> failed;
    if constexpr (std::is_void_v<std::invoke_result_t<const Change&, uripp::uri&>>) {
        change(value);
    } else {
        failed = error_of(change(value));
    }
    EXPECT_TRUE(consistent(value)) << value.text();
    if (failed) {
        EXPECT_EQ(value, before);
    }
    return failed;
}

/// Runs `change(value, o)` by run_change on the value of `text` twice, without and with capacity to spare, so that it
/// writes once into a new buffer and once in place, and both runs must end alike. `change` may record in the outcome
/// `o` what it returns besides an error.
template <class Change> auto change_twice(std::string_view text, const Change& change) -> outcome {
    const auto run = [&change](uripp::uri value) -> outcome {
        outcome o;
        o.failed = run_change(value, [&change, &o](uripp::uri& v) -> decltype(auto) { return change(v, o); });
        o.text = value.text();
        return o;
    };
    const outcome a = run(tight(text));
    const outcome b = run(spare(text));
    EXPECT_EQ(a, b) << text;
    return b;
}

/// The text that `change` leaves, run by change_twice, or "error" when it fails.
template <class Change> auto after(std::string_view text, const Change& change) -> std::string {
    const outcome o =
        change_twice(text, [&change](uripp::uri& value, outcome&) -> decltype(auto) { return change(value); });
    return o.failed ? std::string{"error"} : o.text;
}

/// The error of `change`, which must fail, run by change_twice.
template <class Change> auto failure(std::string_view text, const Change& change) -> std::optional<uripp::error> {
    const outcome o =
        change_twice(text, [&change](uripp::uri& value, outcome&) -> decltype(auto) { return change(value); });
    EXPECT_TRUE(o.failed.has_value()) << text << " gave " << o.text;
    return o.failed;
}

/// Runs `edit` on the proxy that `proxy_of` gives for the value of `text`, by change_twice, and records the iterator
/// or the count it returns.
template <class ProxyOf, class Edit>
auto edited(std::string_view text, const ProxyOf& proxy_of, const Edit& edit) -> outcome {
    return change_twice(
        text, [&proxy_of, &edit](uripp::uri& value, [[maybe_unused]] outcome& o) -> uripp::result<void> {
            auto proxy = proxy_of(value);
            using iterator = std::ranges::iterator_t<decltype(proxy)>;
            using edit_result = std::invoke_result_t<const Edit&, decltype(proxy)&>;
            if constexpr (std::is_same_v<edit_result, iterator>) {
                o.at = index_of(proxy, edit(proxy));
                return {};
            } else if constexpr (std::is_same_v<edit_result, uripp::result<iterator>>) {
                const uripp::result<iterator> r = edit(proxy);
                if (!r) {
                    return std::unexpected{r.error()};
                }
                o.at = index_of(proxy, *r);
                return {};
            } else if constexpr (std::is_same_v<edit_result, uripp::result<void>>) {
                return edit(proxy);
            } else if constexpr (std::is_same_v<edit_result, std::size_t>) {
                o.count = edit(proxy);
                return {};
            } else {
                edit(proxy);
                return {};
            }
        });
}

/// The five components of RFC 3986 section 5.2.1 as their original text; only the path always exists.
struct rfc_components {
    std::optional<std::string> scheme;
    std::optional<std::string> authority;
    std::string path;
    std::optional<std::string> query;
    std::optional<std::string> fragment;
};

inline auto rfc_components_of(std::string_view text) -> rfc_components {
    const uripp::uri_view u = view_of(text);
    const auto part = [](bool exists, std::string_view original) -> std::optional<std::string> {
        return exists ? std::optional<std::string>{original} : std::nullopt;
    };
    return {.scheme = part(u.has_scheme(), u.scheme()),
        .authority = part(u.has_authority(), u.authority()),
        .path = std::string{u.path()},
        .query = part(u.has_query(), u.query()),
        .fragment = part(u.has_fragment(), u.fragment())};
}

/// RFC 3986 section 5.2.4, step by step on an input and an output buffer as the RFC states it, without the library.
inline auto rfc_remove_dot_segments(std::string input) -> std::string {
    std::string output;
    const auto remove_last_segment = [&output]() -> void {
        const std::size_t slash = output.rfind('/');
        output.erase(slash == std::string::npos ? 0 : slash);
    };
    while (!input.empty()) {
        if (input.starts_with("../")) {
            input.erase(0, 3);
        } else if (input.starts_with("./")) {
            input.erase(0, 2);
        } else if (input.starts_with("/./")) {
            input.replace(0, 3, "/");
        } else if (input == "/.") {
            input = "/";
        } else if (input.starts_with("/../")) {
            input.replace(0, 4, "/");
            remove_last_segment();
        } else if (input == "/..") {
            input = "/";
            remove_last_segment();
        } else if (input == "." || input == "..") {
            input.clear();
        } else {
            const std::size_t end = input.find('/', 1);
            const std::size_t length = end == std::string::npos ? input.size() : end;
            output += input.substr(0, length);
            input.erase(0, length);
        }
    }
    return output;
}

/// RFC 3986 section 5.2.3.
inline auto rfc_merge(const rfc_components& base, const std::string& ref_path) -> std::string {
    if (base.authority && base.path.empty()) {
        return "/" + ref_path;
    }
    const std::size_t slash = base.path.rfind('/');
    return slash == std::string::npos ? ref_path : base.path.substr(0, slash + 1) + ref_path;
}

/// The prefix that the legality rules of the library put before `path`, written from the rules themselves.
inline auto rfc_legality_prefix(bool has_scheme, bool has_authority, std::string_view path) -> std::string_view {
    const std::string_view first_segment = path.substr(0, path.find('/'));
    if (has_authority && !path.empty() && !path.starts_with('/')) {
        return "/";
    }
    if (!has_authority && path.starts_with("//")) {
        return "/.";
    }
    if (!has_scheme && !has_authority && !path.starts_with('/') && first_segment.contains(':')) {
        return "./";
    }
    return "";
}

/// `ref` resolved against `base`, which must have a scheme, line by line as the pseudocode of RFC 3986 sections 5.2.2
/// and 5.3 states it; then the path gets the prefix that the legality rules of the library require.
inline auto resolve_by_rfc(std::string_view base, std::string_view ref) -> std::string {
    const rfc_components b = rfc_components_of(base);
    const rfc_components r = rfc_components_of(ref);
    rfc_components t;
    if (r.scheme) {
        t.scheme = r.scheme;
        t.authority = r.authority;
        t.path = rfc_remove_dot_segments(r.path);
        t.query = r.query;
    } else {
        if (r.authority) {
            t.authority = r.authority;
            t.path = rfc_remove_dot_segments(r.path);
            t.query = r.query;
        } else {
            if (r.path.empty()) {
                t.path = b.path;
                t.query = r.query ? r.query : b.query;
            } else {
                if (r.path.starts_with('/')) {
                    t.path = rfc_remove_dot_segments(r.path);
                } else {
                    t.path = rfc_merge(b, r.path);
                    t.path = rfc_remove_dot_segments(t.path);
                }
                t.query = r.query;
            }
            t.authority = b.authority;
        }
        t.scheme = b.scheme;
    }
    t.fragment = r.fragment;

    std::string result;
    if (t.scheme) {
        result += *t.scheme + ":";
    }
    if (t.authority) {
        result += "//" + *t.authority;
    }
    result += rfc_legality_prefix(t.scheme.has_value(), t.authority.has_value(), t.path);
    result += t.path;
    if (t.query) {
        result += "?" + *t.query;
    }
    if (t.fragment) {
        result += "#" + *t.fragment;
    }
    return result;
}

/// Whether `text` has a "%XX" at `i`, written from RFC 3986 section 2.1.
inline auto rfc_percent_at(std::string_view text, std::size_t i) -> bool {
    const auto hex = [](char c) -> bool { return std::string_view{"0123456789ABCDEFabcdef"}.contains(c); };
    return text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) && hex(text[i + 2]);
}

/// RFC 3986 section 6.2.2.2: each "%XX" of an unreserved byte decoded.
inline auto rfc_decode_unreserved(std::string_view text) -> std::string {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (rfc_percent_at(text, i)) {
            const auto c = static_cast<char>(std::stoi(std::string{text.substr(i + 1, 2)}, nullptr, 16));
            if (unreserved().contains(c)) {
                out.push_back(c);
                i += 2;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

/// RFC 3986 section 6.2.2.1: the hexadecimal digits of each "%XX" in uppercase; or, with `lowercase_others`, every
/// other letter in lowercase instead.
inline auto rfc_change_case(std::string_view text, bool lowercase_others) -> std::string {
    const auto upper = [](char c) -> char { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; };
    const auto lower = [](char c) -> char { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (rfc_percent_at(text, i)) {
            out.push_back('%');
            out.push_back(lowercase_others ? text[i + 1] : upper(text[i + 1]));
            out.push_back(lowercase_others ? text[i + 2] : upper(text[i + 2]));
            i += 2;
        } else {
            out.push_back(lowercase_others ? lower(text[i]) : text[i]);
        }
    }
    return out;
}

/// `text` normalized step by step in the order of RFC 3986 sections 6.2.2 and 6.2.3 as the library states its steps,
/// without the normalization code of the library: the components come from view_of, the default ports and the empty
/// paths from the built-in scheme table, and the path gets the prefix of the legality rules.
inline auto normalize_by_rfc(std::string_view text, const uripp::normalize_steps& steps) -> std::string {
    const uripp::uri_view u = view_of(text);
    const auto part = [](bool exists, std::string_view original) -> std::optional<std::string> {
        return exists ? std::optional<std::string>{original} : std::nullopt;
    };
    std::optional<std::string> scheme = part(u.has_scheme(), u.scheme());
    std::optional<std::string> user = part(u.has_userinfo(), u.user());
    std::optional<std::string> password = part(u.has_password(), u.password());
    std::string host{u.host()};
    std::optional<std::string> port = part(u.has_port(), u.port());
    std::string path{u.path()};
    std::optional<std::string> query = part(u.has_query(), u.query());
    std::optional<std::string> fragment = part(u.has_fragment(), u.fragment());

    if (steps.lowercase_scheme && scheme) {
        *scheme = rfc_change_case(*scheme, true);
    }
    const auto each_encoded = [&](const auto& change) -> void {
        for (std::optional<std::string>* c : {&user, &password, &query, &fragment}) {
            if (*c) {
                **c = change(**c);
            }
        }
        host = change(host);
        path = change(path);
    };
    if (steps.decode_unreserved) {
        each_encoded([](const std::string& s) -> std::string { return rfc_decode_unreserved(s); });
    }
    if (steps.uppercase_percent_encoding) {
        each_encoded([](const std::string& s) -> std::string { return rfc_change_case(s, false); });
    }
    if (steps.lowercase_host) {
        host = rfc_change_case(host, true);
    }
    if (steps.canonical_ipv6 && u.host_kind() == uripp::host_kind::ipv6) {
        host = "[" + u.host_ipv6().value_or(uripp::ipv6_address{}).to_string() + "]";
    }
    if (steps.remove_dot_segments && path.starts_with('/')) {
        path = rfc_remove_dot_segments(path);
    }
    const std::optional<uripp::scheme_info> entry = scheme ? uripp::builtin_scheme(*scheme) : std::nullopt;
    if (steps.empty_path_as_slash && u.has_authority() && path.empty() && entry && entry->empty_path_as_slash) {
        path = "/";
    }
    if (steps.remove_empty_port && port && port->empty()) {
        port.reset();
    }
    if (steps.remove_default_port && port && !port->empty() && entry && entry->default_port) {
        const std::size_t first = port->find_first_not_of('0');
        const std::string digits = first == std::string::npos ? "0" : port->substr(first);
        if (digits == std::to_string(*entry->default_port)) {
            port.reset();
        }
    }

    std::string result;
    if (scheme) {
        result += *scheme + ":";
    }
    if (u.has_authority()) {
        result += "//";
        if (user) {
            result += *user + (password ? ":" + *password : "") + "@";
        }
        result += host;
        if (port) {
            result += ":" + *port;
        }
    }
    result += rfc_legality_prefix(scheme.has_value(), u.has_authority(), path);
    result += path;
    if (query) {
        result += "?" + *query;
    }
    if (fragment) {
        result += "#" + *fragment;
    }
    return result;
}

/// The steps whose bits are set in `bits`, the first step in the lowest bit; 512 values cover every combination.
inline auto steps_of(unsigned bits) -> uripp::normalize_steps {
    const auto bit = [bits](unsigned i) -> bool { return ((bits >> i) & 1U) != 0; };
    return uripp::normalize_steps{.lowercase_scheme = bit(0),
        .decode_unreserved = bit(1),
        .uppercase_percent_encoding = bit(2),
        .lowercase_host = bit(3),
        .canonical_ipv6 = bit(4),
        .remove_dot_segments = bit(5),
        .empty_path_as_slash = bit(6),
        .remove_empty_port = bit(7),
        .remove_default_port = bit(8)};
}

/// The steps to try on the input of index `i`: all of them, each alone, the syntax-based ones, and 8 of the 512
/// combinations, so that every 64 inputs go round all of them.
inline auto steps_for(std::size_t i) -> std::vector<uripp::normalize_steps> {
    std::vector<uripp::normalize_steps> steps{steps_of(0x1FFU), steps_of(0x3FU)};
    for (unsigned step = 0; step < 9; ++step) {
        steps.push_back(steps_of(1U << step));
    }
    for (unsigned k = 0; k < 8; ++k) {
        steps.push_back(steps_of(static_cast<unsigned>((i + (std::size_t{k} * 64)) % 512)));
    }
    return steps;
}

/// URI references over what normalization treats apart, those that parse: schemes of both cases, with and without a
/// built-in entry; userinfo; hosts of every kind with "%XX"; empty, default, zero-padded and out-of-range ports; paths
/// with dot segments, "%2E", a legality prefix; queries and fragments with "%XX".
inline auto normalization_texts() -> std::vector<std::string> {
    const std::array<std::string_view, 5> schemes{"", "http:", "HTTP:", "hTtPs:", "foo:"};
    const std::array<std::string_view, 16> authorities{"", "//", "//H", "//h:", "//h:80", "//h:0080", "//h:443",
        "//h:99999", "//u%7eS:P%2a@Ex%41mple.COM:", "//%31.2.3.4", "//[2001:DB8:0:0::1]", "//[::FFFF:C000:280]:80",
        "//[v1.AbC]", "//1.2.3.4:0", "//%7E%2f%41b", "//h:000000000000000000443"};
    const std::array<std::string_view, 13> paths{"", "/", "/a/./b/../c", "/%2E%2E/a", "/.//c", "/a/..//b", "a/../b",
        "%2e/a", "/A%2fB%7e", "/a/.", "./a:b", "/..", "//x"};
    const std::array<std::string_view, 3> rests{"", "?Q=%7e%2f#F%41%2a", "?a/./b"};
    std::vector<std::string> texts;
    for (const std::string_view scheme : schemes) {
        for (const std::string_view authority : authorities) {
            for (const std::string_view path : paths) {
                for (const std::string_view rest : rests) {
                    std::string text =
                        std::string{scheme} + std::string{authority} + std::string{path} + std::string{rest};
                    if (uripp::parse(text).has_value()) {
                        texts.push_back(std::move(text));
                    }
                }
            }
        }
    }
    return texts;
}

} // namespace uripp_test
