#include "uripp/detail/access.hpp"

#include <gtest/gtest.h>

#include <type_traits>

namespace {

using uripp::detail::access;

class sealed {
public:
    [[nodiscard]] constexpr auto offsets() const noexcept -> int { return m_offsets; }

private:
    friend struct uripp::detail::access;

    constexpr sealed(int offsets, int scale) noexcept : m_offsets{offsets * scale} {}

    int m_offsets{};
};

class throwing {
public:
    [[nodiscard]] auto value() const noexcept -> int { return m_value; }

private:
    friend struct uripp::detail::access;

    explicit throwing(int value) noexcept(false) : m_value{value} {}

    int m_value{};
};

static_assert(!std::is_constructible_v<sealed, int, int>);
static_assert(noexcept(access::construct<sealed>(1, 2)));
static_assert(!noexcept(access::construct<throwing>(1)));
static_assert(access::offsets_of(access::construct<sealed>(3, 2)) == 6);

TEST(detail_access, construct_calls_a_private_constructor_with_its_arguments) {
    EXPECT_EQ(access::construct<sealed>(3, 2).offsets(), 6);
    EXPECT_EQ(access::construct<throwing>(4).value(), 4);
}

TEST(detail_access, offsets_of_reads_the_private_table) {
    const auto value = access::construct<sealed>(5, 1);
    EXPECT_EQ(access::offsets_of(value), 5);
}

} // namespace
