#include "fuzz_support.hpp"
#include "invariants.hpp"

#include <cstddef>
#include <cstdint>

extern "C" auto LLVMFuzzerTestOneInput( // NOLINT(readability-identifier-naming): the name that libFuzzer calls
    const std::uint8_t* data, std::size_t size) -> int {
    uripp_test::require(uripp_test::normalize_input_mismatch(uripp_test::input_text(data, size)));
    return 0;
}
