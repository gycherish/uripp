// Replaces the global operator new of the unit tests with one that counts its calls, for the tests of the number of
// allocations (test_support.hpp).

#include "test_support.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <string>

namespace {

std::atomic<std::size_t> all_allocations{0};
std::atomic<std::size_t> large_allocations{0};

} // namespace

auto uripp_test::allocation_count() noexcept -> std::size_t { return all_allocations.load(); }

auto uripp_test::large_allocation_count() noexcept -> std::size_t { return large_allocations.load(); }

auto operator new(std::size_t size) -> void* {
    all_allocations.fetch_add(1, std::memory_order_relaxed);
    if (size >= 32) {
        large_allocations.fetch_add(1, std::memory_order_relaxed);
    }
    if (void* const p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    // The tests never run out of memory; aborting instead of throwing keeps this file valid without exceptions.
    std::abort();
}

auto operator delete(void* p) noexcept -> void { std::free(p); }

auto operator delete(void* p, std::size_t /*size*/) noexcept -> void { std::free(p); }

namespace {

TEST(allocation_count, counts_the_calls_to_operator_new) {
    const uripp_test::allocations_since counter;
    const std::string large(100, 'x');
    EXPECT_EQ(large.size(), 100U);
    EXPECT_GE(counter.all(), 1U);
    EXPECT_EQ(counter.large(), 1U);
}

} // namespace
