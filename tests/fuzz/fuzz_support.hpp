#pragma once

#include "invariants.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

/// The entry that libFuzzer calls with each input; every fuzz_*.cpp defines it.
extern "C" auto LLVMFuzzerTestOneInput( // NOLINT(readability-identifier-naming): the name that libFuzzer calls
    const std::uint8_t* data, std::size_t size) -> int;

#if defined(_MSC_VER) && defined(_DEBUG)
/// The debug runtime of MSVC reports a failed assert and abort() in a dialog that waits for a click, before libFuzzer
/// sees the crash; reported to stderr instead, the crash reaches libFuzzer, which keeps the input. Each fuzz target is
/// a program of one translation unit, so the definition is here once.
extern "C" auto LLVMFuzzerInitialize( // NOLINT(readability-identifier-naming): the name that libFuzzer calls
    int* /*argc*/, char*** /*argv*/) -> int {
    for (const int type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
    return 0;
}
#endif

namespace uripp_test {

inline auto input_text(const std::uint8_t* data, std::size_t size) -> std::string_view {
    return {reinterpret_cast<const char*>(data), size};
}

/// Prints the broken invariant and aborts, so that libFuzzer reports the input as a crash and keeps it.
inline auto require(const mismatch& m) -> void {
    if (m) {
        std::fputs(m->c_str(), stderr);
        std::fputc('\n', stderr);
        std::abort();
    }
}

} // namespace uripp_test
