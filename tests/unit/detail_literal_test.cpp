#include "uripp/detail/literal.hpp"
#include "uripp/error.hpp"

#include <gtest/gtest.h>

#include <type_traits>

namespace {

template <uripp::error E>
constexpr bool ends_constant_evaluation =
    !requires { typename std::bool_constant<(uripp::detail::uri_literal_failed(E), true)>; };

constexpr auto succeeds() noexcept -> void {}

static_assert(requires { typename std::bool_constant<(succeeds(), true)>; });
static_assert(ends_constant_evaluation<uripp::error::input_too_long>);
static_assert(ends_constant_evaluation<uripp::error::result_too_long>);
static_assert(ends_constant_evaluation<uripp::error::invalid_character>);
static_assert(ends_constant_evaluation<uripp::error::invalid_percent_encoding>);
static_assert(ends_constant_evaluation<uripp::error::missing_scheme>);
static_assert(ends_constant_evaluation<uripp::error::scheme_not_allowed>);
static_assert(ends_constant_evaluation<uripp::error::fragment_not_allowed>);
static_assert(ends_constant_evaluation<uripp::error::invalid_ip_literal>);
static_assert(ends_constant_evaluation<uripp::error::invalid_port>);
static_assert(ends_constant_evaluation<uripp::error::colon_in_first_segment>);
static_assert(ends_constant_evaluation<uripp::error::port_out_of_range>);
static_assert(ends_constant_evaluation<uripp::error::delimiter_in_decoded_host>);
static_assert(ends_constant_evaluation<uripp::error::too_many_params>);
static_assert(ends_constant_evaluation<uripp::error::base_not_uri>);
static_assert(ends_constant_evaluation<uripp::error::missing_leading_slash>);
static_assert(ends_constant_evaluation<uripp::error::no_space>);

TEST(detail_literal, uri_literal_failed_returns_at_run_time) {
    for (int i = 1; i <= 16; ++i) {
        uripp::detail::uri_literal_failed(static_cast<uripp::error>(i));
    }
}

} // namespace
