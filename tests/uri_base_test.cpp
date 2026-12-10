#include "test_support.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/error.hpp"
#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <gtest/gtest.h>

#include <concepts>
#include <cstdint>
#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::reference_kind;
using uripp::scheme_table;
using uripp::uri_base;
using uripp::uri_view;
using uripp_test::error_of;

using port_result = uripp::result<std::optional<std::uint16_t>>;

auto port_value(std::uint16_t value) -> port_result { return std::optional<std::uint16_t>{value}; }

/// The view of text that must parse; the empty view when it does not.
auto view_of(std::string_view text) -> uri_view {
    const uripp::result<uri_view> view = uripp::parse(text);
    EXPECT_TRUE(view.has_value()) << text;
    return view ? *view : uri_view{};
}

/// A type of a program's own, derived from uri_view in another namespace.
struct tagged_view : uri_view {
    int tag{};
};

TEST(uri_base, it_is_the_public_base_of_uri_view) {
    static_assert(std::derived_from<uri_view, uri_base>);
    static_assert(std::is_convertible_v<const uri_view&, const uri_base&>);
    static_assert(!std::is_polymorphic_v<uri_base>);
    SUCCEED();
}

TEST(uri_base, it_cannot_be_constructed_copied_or_assigned_on_its_own) {
    static_assert(!std::is_default_constructible_v<uri_base>);
    static_assert(!std::is_constructible_v<uri_base, const uripp::detail::offset_table&>);
    static_assert(!std::is_copy_constructible_v<uri_base>);
    static_assert(!std::is_move_constructible_v<uri_base>);
    static_assert(!std::is_copy_assignable_v<uri_base>);
    static_assert(!std::is_move_assignable_v<uri_base>);
    // A view is still a plain value.
    static_assert(std::is_trivially_copyable_v<uri_view>);
    static_assert(std::is_nothrow_copy_assignable_v<uri_view>);
    SUCCEED();
}

TEST(uri_base, accessors_work_on_a_type_derived_from_uri_view) {
    const tagged_view uri{view_of("HTTP://u:p%40ss@[::1]:0443/a/b%2F?k=v&w#f"), 7};
    EXPECT_EQ(uri.tag, 7);
    EXPECT_EQ(uri.scheme(), "HTTP");
    EXPECT_EQ(uri.authority(), "u:p%40ss@[::1]:0443");
    EXPECT_EQ(uri.decoded_password(), "p@ss");
    EXPECT_EQ(uri.host_kind(), host_kind::ipv6);
    EXPECT_EQ(uri.host_address(), "::1");
    EXPECT_EQ(uri.host_ipv6().transform(&uripp::ipv6_address::to_string), "::1");
    EXPECT_EQ(uri.port_number(), port_value(443));
    EXPECT_EQ(uri.effective_port(scheme_table{}), port_value(443));
    EXPECT_EQ(uri.reference_kind(), reference_kind::uri);
    EXPECT_EQ(uri.segments().size(), 2U);
    EXPECT_EQ(uri.params().find("k")->value(), "v");
    EXPECT_EQ(uri.display_text(), "HTTP://u@[::1]:0443/a/b%2F?k=v&w#f");
    EXPECT_EQ(error_of(view_of("//%2F").decoded_host()), error::delimiter_in_decoded_host);
}

TEST(uri_base, the_stream_operator_and_the_formatter_take_any_derived_type) {
    const tagged_view uri{view_of("http://h/p?q"), 1};
    // The stream operator is in namespace uripp; argument-dependent lookup finds it through the base.
    std::ostringstream os;
    os << uri;
    EXPECT_EQ(os.str(), "http://h/p?q");
    static_assert(std::formattable<tagged_view, char>);
    static_assert(std::formattable<uri_view, char>);
    EXPECT_EQ(std::format("{:.4}", uri), "http");
    EXPECT_EQ(std::format("[{:>14}]", view_of("http://h/")), "[     http://h/]");
}

TEST(uri_base, the_library_reads_the_offset_table_through_access) {
    constexpr std::string_view text = "http://u:p@h:80/a?q#f";
    const uri_view view = view_of(text);
    EXPECT_EQ(uripp::detail::access::offsets_of(view), *uripp::detail::parse_offsets(text));
    const tagged_view derived{view, 0};
    EXPECT_EQ(uripp::detail::access::offsets_of(derived), *uripp::detail::parse_offsets(text));
}

TEST(uri_base, accessors_on_a_temporary_view_hold_until_the_end_of_the_statement) {
    const std::string text = "http://h/path";
    EXPECT_EQ(std::string{uripp::parse(text)->path()}, "/path");
    EXPECT_EQ(view_of("http://h/a/b").segments().size(), 2U);
}

} // namespace
