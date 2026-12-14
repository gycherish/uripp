#pragma once

#include "invariants.hpp"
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
    *os << uripp_test::steps_digits(steps);
}

} // namespace uripp

namespace uripp::detail {

inline auto PrintTo(const text_range& r, std::ostream* os) -> void { // NOLINT(readability-identifier-naming)
    *os << "[" << r.begin << ", " << r.end << ")";
}

} // namespace uripp::detail

namespace uripp_test {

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

/// The elements of `range` from the last to the first, as walk_backward gives them; a failure when the walk does not
/// end at begin().
template <class Range> auto walked_backward(const Range& range) -> std::vector<std::ranges::range_value_t<Range>> {
    auto elements = walk_backward(range);
    EXPECT_TRUE(elements.has_value());
    return elements.value_or(std::vector<std::ranges::range_value_t<Range>>{});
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
        "%2e/a", "/A%2fB%7e%c3%A9", "/a/.", "./a:b", "/..", "//x"};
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

/// `count` fuzz inputs of edits as edit_mismatch reads them, of the parameters when `params` and of the segments
/// otherwise: a starting text, and edits with keys and values drawn from tokens that make valid and invalid segments,
/// keys and values.
inline auto edit_inputs(bool params, std::size_t count) -> std::vector<std::string> {
    const std::array<std::string_view, 13> starts{"", "http://h", "http://h/", "http://h/a/b?x=1&y=2;z#f", "a/b",
        "/a//b", "./a:b", "s:/.//a", "//h?a&&b=", "?=1", "?&a", "a:b/c?k=v+w%20&K", "?a;b=1;a"};
    const std::array<std::string_view, 17> tokens{
        "", "a", "b", "k", "K", ".", "..", "a:b", "a b", "%41", "%", "/", "x=1", "&", ";", "+", "%2B"};
    std::mt19937 random{params ? 2U : 1U};
    const auto byte = [&random]() -> char { return static_cast<char>(random() % 256); };
    const auto token = [&random, &tokens]() -> std::string_view { return tokens[random() % tokens.size()]; };
    std::vector<std::string> inputs;
    for (std::size_t n = 0; n < count; ++n) {
        std::string input{static_cast<char>(n % 8)};
        input += sized(starts[random() % starts.size()]);
        for (std::size_t edit = 0; edit < 4; ++edit) {
            input += static_cast<char>((static_cast<unsigned char>(byte()) & 0xFEU) | (params ? 1U : 0U));
            input += byte();
            input += byte();
            const unsigned size = random() % 4;
            input += static_cast<char>(size);
            for (unsigned element = 0; element < size; ++element) {
                const char flags = byte();
                input += flags;
                input += sized(token());
                if ((static_cast<unsigned char>(flags) & 1U) != 0) {
                    input += sized(token());
                }
            }
        }
        inputs.push_back(std::move(input));
    }
    return inputs;
}

} // namespace uripp_test
