// The replacement of the global operator new applies to every test linked into the same binary.

#include "test_support.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <string>

namespace {

std::atomic<std::size_t> all_allocations{0};
std::atomic<std::size_t> large_allocations{0};
std::atomic<bool> next_large_allocation_fails{false};

} // namespace

auto uripp_test::allocation_count() noexcept -> std::size_t { return all_allocations.load(); }

auto uripp_test::large_allocation_count() noexcept -> std::size_t { return large_allocations.load(); }

auto uripp_test::fail_next_large_allocation() noexcept -> void { next_large_allocation_fails.store(true); }

auto operator new(std::size_t size) -> void* {
    if (size >= 32 && next_large_allocation_fails.exchange(false)) {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
        throw std::bad_alloc{};
#else
        std::abort();
#endif
    }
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

// What the default nothrow form does. It is replaced too because memory from it is freed by the operator delete below:
// libstdc++ gets the buffer of std::stable_sort from it, and AddressSanitizer reports its own operator new paired with
// free.
auto operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept -> void* {
#if defined(__cpp_exceptions) || defined(_CPPUNWIND)
    try {
        return ::operator new(size);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
#else
    return ::operator new(size);
#endif
}

// Once GCC inlines a std::allocator call of operator new, it pairs that call with the free below and warns, although
// replacing the global allocation functions with malloc and free is valid.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

auto operator delete(void* p) noexcept -> void { std::free(p); }

auto operator delete(void* p, std::size_t /*size*/) noexcept -> void { std::free(p); }

auto operator delete(void* p, const std::nothrow_t& /*tag*/) noexcept -> void { std::free(p); }

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace {

TEST(allocation_count, counts_the_calls_to_operator_new) {
    const uripp_test::allocations_since counter;
    const std::string large(100, 'x');
    EXPECT_EQ(large.size(), 100U);
    EXPECT_GE(counter.all(), 1U);
    EXPECT_EQ(counter.large(), 1U);
}

} // namespace
