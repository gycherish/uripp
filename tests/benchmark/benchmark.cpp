// Times uripp on the top100 data set of ada-url/url-dataset: about 100 000 URLs found on the most visited sites. Each
// benchmark handles every URL once per iteration and reports the time per URL. Normalization, comparison and edits
// take only the URLs that parse. Times are wall-clock times: the CPU time of Windows advances in steps of about 16 ms.

#include "benchmark_support.hpp"
#include "uripp.hpp"

#include <benchmark/benchmark.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace {

using uripp::uri;
using uripp::uri_view;
using uripp_benchmark::for_each_item;
using uripp_benchmark::top100;
using uripp_benchmark::top100_bytes;

auto parsed_views() -> const std::vector<uri_view>& {
    static const std::vector<uri_view> views = [] -> std::vector<uri_view> {
        std::vector<uri_view> out;
        for (const std::string& url : top100()) {
            if (const auto view = uripp::parse(url)) {
                out.push_back(*view);
            }
        }
        return out;
    }();
    return views;
}

auto parsed_bytes() -> std::size_t {
    std::size_t bytes = 0;
    for (const uri_view view : parsed_views()) {
        bytes += view.text().size();
    }
    return bytes;
}

auto parsed_values() -> const std::vector<uri>& {
    static const std::vector<uri> values = [] -> std::vector<uri> {
        std::vector<uri> out;
        out.reserve(parsed_views().size());
        for (const uri_view view : parsed_views()) {
            out.emplace_back(view);
        }
        return out;
    }();
    return values;
}

/// Each parsed URL with its syntax-based normalization, which it equals.
auto with_normalized() -> const std::vector<std::pair<uri_view, uri>>& {
    static const std::vector<std::pair<uri_view, uri>> pairs = [] -> std::vector<std::pair<uri_view, uri>> {
        std::vector<std::pair<uri_view, uri>> out;
        out.reserve(parsed_views().size());
        for (const uri_view view : parsed_views()) {
            if (auto normalized = uripp::normalize(view, uripp::syntax_normalization)) {
                out.emplace_back(view, std::move(*normalized));
            }
        }
        return out;
    }();
    return pairs;
}

auto parse_view(benchmark::State& state) -> void {
    for_each_item(state, top100(), top100_bytes(), [](const std::string& url) -> bool {
        auto view = uripp::parse(url);
        benchmark::DoNotOptimize(view);
        return view.has_value();
    });
}
BENCHMARK(parse_view)->UseRealTime();

auto parse_value(benchmark::State& state) -> void {
    for_each_item(state, top100(), top100_bytes(), [](const std::string& url) -> bool {
        auto value = uri::parse(url);
        benchmark::DoNotOptimize(value);
        return value.has_value();
    });
}
BENCHMARK(parse_value)->UseRealTime();

auto normalize(benchmark::State& state) -> void {
    for_each_item(state, parsed_views(), parsed_bytes(), [](uri_view view) -> bool {
        auto normalized = uripp::normalize(view, uripp::syntax_normalization);
        benchmark::DoNotOptimize(normalized);
        return normalized.has_value();
    });
}
BENCHMARK(normalize)->UseRealTime();

auto normalized_equals(benchmark::State& state) -> void {
    for_each_item(state, with_normalized(), parsed_bytes(), [](const std::pair<uri_view, uri>& pair) -> bool {
        return uripp::normalized_equals(pair.first, pair.second, uripp::syntax_normalization);
    });
}
BENCHMARK(normalized_equals)->UseRealTime();

auto normalized_hash(benchmark::State& state) -> void {
    for_each_item(state, parsed_views(), parsed_bytes(), [](uri_view view) -> bool {
        std::size_t hash = uripp::normalized_hash<uripp::syntax_normalization>{}(view);
        benchmark::DoNotOptimize(hash);
        return true;
    });
}
BENCHMARK(normalized_hash)->UseRealTime();

/// Times `change` on a copy of each parsed URL, the copy included: subtract the time of copy_value.
template <class Change> auto edit_copies(benchmark::State& state, const Change& change) -> void {
    for_each_item(state, parsed_values(), parsed_bytes(), [&change](const uri& value) -> bool {
        uri copy = value;
        const bool changed = change(copy);
        benchmark::DoNotOptimize(copy);
        return changed;
    });
}

auto copy_value(benchmark::State& state) -> void {
    edit_copies(state, [](uri&) -> bool { return true; });
}
BENCHMARK(copy_value)->UseRealTime();

auto set_host(benchmark::State& state) -> void {
    edit_copies(state, [](uri& u) -> bool { return u.set_host("example.com").has_value(); });
}
BENCHMARK(set_host)->UseRealTime();

auto set_path(benchmark::State& state) -> void {
    edit_copies(state, [](uri& u) -> bool { return u.set_path("/a/b").has_value(); });
}
BENCHMARK(set_path)->UseRealTime();

auto set_query(benchmark::State& state) -> void {
    edit_copies(state, [](uri& u) -> bool { return u.set_query("q=1").has_value(); });
}
BENCHMARK(set_query)->UseRealTime();

auto push_back_segment(benchmark::State& state) -> void {
    edit_copies(state, [](uri& u) -> bool { return u.segments().push_back("x").has_value(); });
}
BENCHMARK(push_back_segment)->UseRealTime();

auto append_param(benchmark::State& state) -> void {
    edit_copies(state, [](uri& u) -> bool { return u.params().append("k", "v").has_value(); });
}
BENCHMARK(append_param)->UseRealTime();

} // namespace
