// Each operation, given the input that makes it slowest, must take time that grows at most twice as fast as its input:
// from 1 KiB to 1 MiB of input, at most 2048 times as long. Every fourfold step is checked, so quadratic work in a loop
// over the input fails at a few KiB instead of running for minutes.

#include "uripp.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <ostream>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using uripp::uri;
using uripp::uri_view;

/// Keeps the compiler from dropping a result that nothing else reads.
volatile std::size_t sink{};

template <class T> auto keep(T value) -> void { sink = static_cast<std::size_t>(value); }

auto times(std::string_view pattern, std::size_t count) -> std::string {
    std::string out;
    out.reserve(pattern.size() * count);
    for (std::size_t i = 0; i < count; ++i) {
        out += pattern;
    }
    return out;
}

/// `pattern` repeated to `length` bytes, rounded down to whole patterns.
auto repeat(std::string_view pattern, std::size_t length) -> std::string {
    return times(pattern, length / pattern.size());
}

/// Two URIs of about `length` bytes that are equal after scheme_normalization, the first only after every one of its
/// steps.
auto equivalent_texts(std::size_t length) -> std::pair<std::string, std::string> {
    constexpr std::string_view messy = "%7e/./b/../";
    const std::size_t count = length / messy.size();
    return {"HTTP://H/" + times(messy, count), "http://h/" + times("~/", count)};
}

auto value_of(std::string_view text) -> uri {
    auto u = uri::parse(text);
    EXPECT_TRUE(u.has_value()) << text.substr(0, 40);
    return u ? std::move(*u) : uri{};
}

/// A group of copies of `element`, one for every 4 bytes of `length`.
template <class T> auto group_of(T element, std::size_t length) -> std::vector<T> {
    return std::vector<T>(length / 4, element);
}

/// One run of an operation on an input made beforehand, which the test times.
using run = std::function<void()>;

struct timed_operation {
    std::string_view name{};
    /// Makes the input of a given length, and gives the run on it.
    std::function<run(std::size_t length)> make{};
};

auto PrintTo(const timed_operation& op, std::ostream* out) -> void { // NOLINT(readability-identifier-naming)
    *out << op.name;
}

/// A run that keeps what `act` gives from `text`.
template <class Act> auto on_text(std::string text, Act act) -> run {
    return [text = std::move(text), act = std::move(act)]() -> void { keep(act(text)); };
}

/// A run that parses `text` as a view and keeps what `read` gives from it.
template <class Read> auto on_view(std::string text, Read read) -> run {
    return [text = std::move(text), read = std::move(read)]() -> void {
        const auto view = uripp::parse(text);
        if (view) {
            keep(read(*view));
        }
    };
}

/// A run that changes a copy of the URI `text` by `change`. The copy reuses one buffer, so that the run allocates no
/// more than the change itself.
template <class Change> auto on_copy(std::string_view text, Change change) -> run {
    return [u = value_of(text), change = std::move(change), work = uri{}]() mutable -> void {
        work = u;
        keep(change(work));
    };
}

constexpr uripp::query_rules many_params{.max_params = std::numeric_limits<std::size_t>::max()};

auto parse_operations() -> std::vector<timed_operation> {
    return {
        {.name = "parse_percent_encoded_path",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h/" + repeat("%41", n), [](uri_view v) -> std::size_t { return v.path().size(); });
            }},
        {.name = "parse_userinfo_of_colons",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://" + repeat("a:", n) + "@h/", [](uri_view v) -> std::size_t { return v.user().size(); });
            }},
        {.name = "parse_long_host_name",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://" + repeat("a.", n) + "/", [](uri_view v) -> std::size_t { return v.host().size(); });
            }},
        {.name = "parse_ipvfuture",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://[v1." + repeat("a", n) + "]/", [](uri_view v) -> std::size_t { return v.host().size(); });
            }},
        {.name = "parse_port_of_many_digits",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h:" + repeat("0", n) + "/", [](uri_view v) -> std::size_t { return v.port().size(); });
            }},
        {.name = "parse_many_segments",
            .make = [](std::size_t n) -> run {
                return on_view("http://h" + repeat("/a", n), [](uri_view v) -> std::size_t { return v.path().size(); });
            }},
        {.name = "parse_colon_in_first_segment",
            .make = [](std::size_t n) -> run {
                return on_text(
                    repeat("1", n) + ":", [](std::string_view t) -> bool { return uripp::parse(t).has_value(); });
            }},
        {.name = "parse_many_params",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h/?" + repeat("a=b&", n), [](uri_view v) -> std::size_t { return v.query().size(); });
            }},
        {.name = "parse_fragment",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h/#" + repeat("?/", n), [](uri_view v) -> std::size_t { return v.fragment().size(); });
            }},
        {.name = "parse_value",
            .make = [](std::size_t n) -> run {
                return on_text("http://h/" + repeat("%41", n),
                    [](std::string_view t) -> bool { return uri::parse(t).has_value(); });
            }},
        {.name = "parse_origin_form",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("/%41", n),
                    [](std::string_view t) -> bool { return uripp::parse_origin_form(t).has_value(); });
            }},
        {.name = "parse_authority",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("a:", n) + "@h:80",
                    [](std::string_view t) -> bool { return uripp::parse_authority(t).has_value(); });
            }},
        {.name = "parse_path",
            .make = [](std::size_t n) -> run {
                return on_text(
                    repeat("/a:", n), [](std::string_view t) -> bool { return uripp::parse_path(t).has_value(); });
            }},
        {.name = "parse_query",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("a=%41&", n),
                    [](std::string_view t) -> bool { return uripp::parse_query(t, many_params).has_value(); });
            }},
        {.name = "from_origin_form",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("/a", n / 2) + "?" + repeat("a=b&", n / 2), [](std::string_view t) -> bool {
                    const auto view = uripp::parse_origin_form(t);
                    return view && uri::from_origin_form(*view);
                });
            }},
    };
}

auto read_operations() -> std::vector<timed_operation> {
    return {
        {.name = "decoded_path",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h/" + repeat("%41", n), [](uri_view v) -> std::size_t { return v.decoded_path().size(); });
            }},
        {.name = "decoded_host",
            .make = [](std::size_t n) -> run {
                return on_view("http://" + repeat("%41", n) + "/",
                    [](uri_view v) -> std::size_t { return v.decoded_host()->size(); });
            }},
        {.name = "segments_forward",
            .make = [](std::size_t n) -> run {
                return on_view("http://h" + repeat("/a", n),
                    [](uri_view v) -> std::ptrdiff_t { return std::ranges::distance(v.segments()); });
            }},
        {.name = "segments_backward",
            .make = [](std::size_t n) -> run {
                return on_view("http://h" + repeat("/a", n), [](uri_view v) -> std::ptrdiff_t {
                    return std::ranges::distance(v.segments() | std::views::reverse);
                });
            }},
        {.name = "segments_size",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h" + repeat("/a", n), [](uri_view v) -> std::size_t { return v.segments().size(); });
            }},
        {.name = "params_find_absent_key",
            .make = [](std::size_t n) -> run {
                return on_view("http://h/?" + repeat("a=1&", n), [](uri_view v) -> bool {
                    const auto params = v.params();
                    return params.find("z") == params.end();
                });
            }},
        {.name = "params_find_last_of_absent_key",
            .make = [](std::size_t n) -> run {
                return on_view("http://h/?" + repeat("a=1&", n), [](uri_view v) -> bool {
                    const auto params = v.params();
                    return params.find_last("z") == params.end();
                });
            }},
        {.name = "params_count",
            .make = [](std::size_t n) -> run {
                return on_view(
                    "http://h/?" + repeat("a=1&", n), [](uri_view v) -> std::size_t { return v.params().count("a"); });
            }},
        {.name = "params_to_vector",
            .make = [](std::size_t n) -> run {
                return on_view("http://h/?" + repeat("a=%41&", n),
                    [](uri_view v) -> std::size_t { return v.params(many_params).to_vector()->size(); });
            }},
        {.name = "display_text",
            .make = [](std::size_t n) -> run {
                return on_view("http://u:" + repeat("%41", n) + "@h/" + repeat("%41", n),
                    [](uri_view v) -> std::size_t { return v.display_text().size(); });
            }},
        {.name = "format",
            .make = [](std::size_t n) -> run {
                return on_view("http://h/" + repeat("%41", n),
                    [](uri_view v) -> std::size_t { return std::format("{}", v).size(); });
            }},
        {.name = "normalized_equals",
            .make = [](std::size_t n) -> run {
                return [texts = equivalent_texts(n)]() -> void {
                    keep(uripp::normalized_equals(
                        *uripp::parse(texts.first), *uripp::parse(texts.second), uripp::scheme_normalization));
                };
            }},
        {.name = "normalized_compare",
            .make = [](std::size_t n) -> run {
                return [texts = equivalent_texts(n)]() -> void {
                    keep(std::is_eq(uripp::normalized_compare(
                        *uripp::parse(texts.first), *uripp::parse(texts.second), uripp::scheme_normalization)));
                };
            }},
        {.name = "normalized_hash",
            .make = [](std::size_t n) -> run {
                return on_view(equivalent_texts(n).first,
                    [](uri_view v) -> std::size_t { return uripp::normalized_hash<uripp::scheme_normalization>{}(v); });
            }},
    };
}

auto encoding_operations() -> std::vector<timed_operation> {
    return {
        {.name = "encode",
            .make = [](std::size_t n) -> run {
                return on_text(repeat(" ", n),
                    [](std::string_view t) -> std::size_t { return uripp::encode(t, uripp::unreserved_chars).size(); });
            }},
        {.name = "encoded_size",
            .make = [](std::size_t n) -> run {
                return on_text(repeat(" ", n),
                    [](std::string_view t) -> std::size_t { return uripp::encoded_size(t, uripp::unreserved_chars); });
            }},
        {.name = "encode_into_buffer",
            .make = [](std::size_t n) -> run {
                return [bytes = repeat(" ", n), out = std::string(3 * n, '\0')]() mutable -> void {
                    keep(uripp::encode(out, bytes, uripp::unreserved_chars).value_or(0));
                };
            }},
        {.name = "decode",
            .make = [](std::size_t n) -> run {
                return on_text(
                    repeat("%41", n), [](std::string_view t) -> std::size_t { return uripp::decode(t)->size(); });
            }},
        {.name = "decoded_size",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("%41", n),
                    [](std::string_view t) -> std::size_t { return uripp::decoded_size(t).value_or(0); });
            }},
        {.name = "decode_into_buffer",
            .make = [](std::size_t n) -> run {
                return [text = repeat("%41", n), out = std::string(n, '\0')]() mutable -> void {
                    keep(uripp::decode(out, text).value_or(0));
                };
            }},
        {.name = "validate",
            .make = [](std::size_t n) -> run {
                return on_text(repeat("%41", n),
                    [](std::string_view t) -> bool { return uripp::validate(t, uripp::path_chars).has_value(); });
            }},
        {.name = "decoded_equals",
            .make = [](std::size_t n) -> run {
                return [text = repeat("%41", n), bytes = times("A", n / 3)]() -> void {
                    keep(uripp::decoded_equals(text, bytes));
                };
            }},
    };
}

auto modify_operations() -> std::vector<timed_operation> {
    using text_pair = std::pair<std::string_view, std::string_view>;
    return {
        {.name = "set_path_before_long_query",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h/?" + repeat("a=b&", n), [](uri& u) -> bool { return u.set_path("/x").has_value(); });
            }},
        {.name = "set_query_after_long_path",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h" + repeat("/a", n), [](uri& u) -> bool { return u.set_query("x").has_value(); });
            }},
        {.name = "set_host_before_long_path",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h" + repeat("/a", n), [](uri& u) -> bool { return u.set_host("example.com").has_value(); });
            }},
        {.name = "set_decoded_path",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h/",
                    [path = repeat("/ ", n)](uri& u) -> bool { return u.set_decoded_path(path).has_value(); });
            }},
        {.name = "segments_push_back",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h" + repeat("/a", n),
                    [](uri& u) -> bool { return u.segments().push_back("b").has_value(); });
            }},
        {.name = "segments_erase_first",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h" + repeat("/a", n), [](uri& u) -> std::size_t {
                    auto segments = u.segments();
                    segments.erase(segments.begin());
                    return u.path().size();
                });
            }},
        {.name = "segments_assign_group",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h/", [group = group_of(std::string_view{"a%20"}, n)](uri& u) -> bool {
                    return u.segments().assign(group).has_value();
                });
            }},
        {.name = "segments_replace_all",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h" + repeat("/a", n), [group = group_of(std::string_view{"b"}, n)](uri& u) -> bool {
                        auto segments = u.segments();
                        return segments.replace(segments.begin(), segments.end(), group).has_value();
                    });
            }},
        {.name = "params_erase_every_match",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h/?" + repeat("a=1&", n), [](uri& u) -> std::size_t { return u.params().erase("a"); });
            }},
        {.name = "params_set_over_duplicates",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h/?" + repeat("a=1&", n),
                    [](uri& u) -> bool { return u.params().set("a", "2").has_value(); });
            }},
        {.name = "params_append_group",
            .make = [](std::size_t n) -> run {
                return on_copy("http://h/", [group = group_of(text_pair{"a", "b%20"}, n)](uri& u) -> bool {
                    return u.params().append(group).has_value();
                });
            }},
        {.name = "params_assign_group",
            .make = [](std::size_t n) -> run {
                return on_copy(
                    "http://h/?" + repeat("a=1&", n), [group = group_of(text_pair{"a", "b"}, n)](uri& u) -> bool {
                        return u.params().assign(group).has_value();
                    });
            }},
        {.name = "resolve_many_dot_segments",
            .make = [](std::size_t n) -> run {
                return [base = "http://h" + repeat("/a", n / 2), ref = repeat("../", n / 2)]() -> void {
                    keep(uripp::resolve(*uripp::parse(base), *uripp::parse(ref)).has_value());
                };
            }},
        {.name = "normalize_dot_segments",
            .make = [](std::size_t n) -> run {
                return on_view("http://h" + repeat("/./a/..", n), [](uri_view v) -> std::size_t {
                    return uripp::normalize(v, uripp::scheme_normalization)->path().size();
                });
            }},
        {.name = "normalize_percent_encoding",
            .make = [](std::size_t n) -> run {
                return on_view("HTTP://H/" + repeat("%7e%4a", n), [](uri_view v) -> std::size_t {
                    return uripp::normalize(v, uripp::scheme_normalization)->path().size();
                });
            }},
        {.name = "normalize_in_place",
            .make = [](std::size_t n) -> run {
                return on_copy(equivalent_texts(n).first, [](uri& u) -> bool {
                    return uripp::normalize_in_place(u, uripp::scheme_normalization).has_value();
                });
            }},
    };
}

auto operations() -> std::vector<timed_operation> {
    std::vector<timed_operation> all;
    for (const std::vector<timed_operation>& part :
        {parse_operations(), read_operations(), encoding_operations(), modify_operations()}) {
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}

constexpr std::size_t shortest = std::size_t{1} << 10;
constexpr std::size_t longest = std::size_t{1} << 20;

/// Seconds per run, over a trial that repeats the run for at least a millisecond.
auto seconds_per_run(const run& once) -> double {
    using clock = std::chrono::steady_clock;
    std::size_t runs = 0;
    const clock::time_point start = clock::now();
    clock::duration elapsed{};
    do {
        once();
        ++runs;
        elapsed = clock::now() - start;
    } while (elapsed < std::chrono::milliseconds{1});
    return std::chrono::duration<double>(elapsed).count() / static_cast<double>(runs);
}

/// How many times as long a run on `length` bytes takes as one on the shortest input. Each takes its least time over
/// five trials, and their trials alternate, so that a change in the speed of the machine affects both alike.
auto growth(const timed_operation& op, std::size_t length) -> double {
    const run longer = op.make(length);
    const run shorter = op.make(shortest);
    double least_longer = std::numeric_limits<double>::infinity();
    double least_shorter = std::numeric_limits<double>::infinity();
    for (int trial = 0; trial < 5; ++trial) {
        least_shorter = std::min(least_shorter, seconds_per_run(shorter));
        least_longer = std::min(least_longer, seconds_per_run(longer));
    }
    return least_longer / least_shorter;
}

class linear_time : public testing::TestWithParam<timed_operation> {};

TEST_P(linear_time, grows_at_most_twice_as_fast_as_its_input) {
    for (std::size_t length = 4 * shortest; length <= longest; length *= 4) {
        const double limit = 2.0 * static_cast<double>(length) / static_cast<double>(shortest);
        double ratio = growth(GetParam(), length);
        // Another program on the machine can slow a measurement down, but not every one of three; work that grows
        // faster than its input exceeds the limit in all of them.
        for (int retry = 0; retry < 2 && ratio > limit; ++retry) {
            ratio = std::min(ratio, growth(GetParam(), length));
        }
        ASSERT_LE(ratio, limit) << "from " << shortest << " to " << length << " bytes";
    }
}

INSTANTIATE_TEST_SUITE_P(every_operation, linear_time, testing::ValuesIn(operations()),
    [](const testing::TestParamInfo<timed_operation>& info) -> std::string { return std::string{info.param.name}; });

} // namespace
