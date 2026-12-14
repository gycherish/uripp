#include "uripp/detail/arrow_proxy.hpp"

#include <gtest/gtest.h>

#include <string_view>

namespace {

using uripp::detail::arrow_proxy;

static_assert(arrow_proxy<std::string_view>{"abc"}->size() == 3);

TEST(detail_arrow_proxy, points_to_the_value_it_holds) {
    const arrow_proxy<std::string_view> proxy{"abc"};
    EXPECT_EQ(proxy.operator->(), &proxy.value);
    EXPECT_EQ(proxy->substr(1), "bc");
}

} // namespace
