#pragma once

#include <benchmark/benchmark.h>

#include <cstddef>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace uripp_benchmark {

/// The URLs of the top100 data set of ada-url/url-dataset, read as the benchmarks of ada read them: one per line, the
/// white space around each removed, empty lines skipped. Empty when the file cannot be read.
inline auto top100() -> const std::vector<std::string>& {
    static const std::vector<std::string> urls = [] -> std::vector<std::string> {
        constexpr std::string_view white_space = " \t\n\v\f\r";
        std::vector<std::string> out;
        std::ifstream in{URIPP_TOP100, std::ios::binary};
        for (std::string line; std::getline(in, line);) {
            const std::size_t first = line.find_first_not_of(white_space);
            if (first != std::string::npos) {
                out.push_back(line.substr(first, line.find_last_not_of(white_space) - first + 1));
            }
        }
        return out;
    }();
    return urls;
}

inline auto top100_bytes() -> std::size_t {
    std::size_t bytes = 0;
    for (const std::string& url : top100()) {
        bytes += url.size();
    }
    return bytes;
}

/// Calls `handle` on each of `items` once per iteration, and reports the time per item, the items and the bytes of
/// their URLs per second, and how many items `handle` accepted. `bytes` is the size of the URLs that the items come
/// from. Skips the benchmark when there are no items, as when the data set could not be read.
template <class Item, class Handle>
auto for_each_item(benchmark::State& state, const std::vector<Item>& items, std::size_t bytes, const Handle& handle)
    -> void {
    if (items.empty()) {
        state.SkipWithError(
            "no URLs: run the benchmark with `xmake run`, which downloads the data set to " URIPP_TOP100);
        return;
    }
    std::size_t accepted = 0;
    for ([[maybe_unused]] auto iteration : state) {
        accepted = 0;
        for (const Item& item : items) {
            accepted += handle(item) ? 1U : 0U;
        }
    }
    const auto count = static_cast<double>(items.size());
    // The flags are a bit mask, combined as such.
    // NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto per_item =
        static_cast<benchmark::Counter::Flags>(static_cast<int>(benchmark::Counter::kIsIterationInvariantRate) |
            static_cast<int>(benchmark::Counter::kInvert));
    // NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)
    state.counters["accepted"] = static_cast<double>(accepted);
    state.counters["time/url"] = benchmark::Counter(count, per_item);
    state.counters["url/s"] = benchmark::Counter(count, benchmark::Counter::kIsIterationInvariantRate);
    state.counters["bytes/s"] = benchmark::Counter(
        static_cast<double>(bytes), benchmark::Counter::kIsIterationInvariantRate, benchmark::Counter::kIs1024);
}

} // namespace uripp_benchmark
