#include "test_support.hpp"
#include "uripp/detail/authority.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace {

using uripp::error;
using uripp::host_kind;
using uripp::detail::component;
using uripp::detail::no_position;
using uripp::detail::parse_offsets;
using uripp::detail::text_range;
using uripp::detail::validate_component;
using uripp_test::error_of;

TEST(detail_authority, scan_authority_finds_the_delimiters) {
    using marks = std::array<std::size_t, 5>;
    const auto scan = [](std::string_view text, std::size_t begin, bool stop_at_delimiters) -> marks {
        const uripp::detail::authority_marks m = uripp::detail::scan_authority(text, begin, stop_at_delimiters);
        return {m.end, m.at, m.userinfo_colon, m.colon, m.bracket};
    };
    EXPECT_EQ(scan("//u:p@h:80/x", 2, true), (marks{10, 5, 3, 7, no_position}));
    EXPECT_EQ(scan("//[::1]:8?q", 2, true), (marks{9, no_position, no_position, 3, 6}));
    EXPECT_EQ(scan("h/x?y#z", 0, true), (marks{1, no_position, no_position, no_position, no_position}));
    EXPECT_EQ(scan("h/x?y#z", 0, false), (marks{7, no_position, no_position, no_position, no_position}));
    // The first '@' forgets the ':' and ']' before it; a later '@' changes nothing.
    EXPECT_EQ(scan("u:]@h@x:1", 0, false), (marks{9, 3, 1, 7, no_position}));
    EXPECT_EQ(scan("", 0, true), (marks{0, no_position, no_position, no_position, no_position}));
}

TEST(detail_authority, check_ip_literal_tells_ipv6_from_ipvfuture) {
    using uripp::detail::check_ip_literal;
    EXPECT_EQ(check_ip_literal("[::1]", 0, 4), host_kind::ipv6);
    EXPECT_EQ(check_ip_literal("x[v1.a]", 1, 6), host_kind::ipvfuture);
    EXPECT_EQ(check_ip_literal("[V1.a]", 0, 5), host_kind::ipvfuture);
    EXPECT_EQ(error_of(check_ip_literal("[::1", 0, no_position)), error::invalid_ip_literal);
    EXPECT_EQ(error_of(check_ip_literal("[]", 0, 1)), error::invalid_ip_literal);
    EXPECT_EQ(error_of(check_ip_literal("[1.2.3.4]", 0, 8)), error::invalid_ip_literal);
    EXPECT_EQ(error_of(check_ip_literal("[v1.]", 0, 4)), error::invalid_ip_literal);
}

TEST(detail_authority, check_port_takes_digits_only) {
    using uripp::detail::check_port;
    EXPECT_TRUE(check_port("").has_value());
    EXPECT_TRUE(check_port("0080").has_value());
    EXPECT_TRUE(check_port(std::string(1000, '9')).has_value());
    EXPECT_EQ(error_of(check_port("8a")), error::invalid_port);
    EXPECT_EQ(error_of(check_port(" 1")), error::invalid_port);
    EXPECT_EQ(error_of(check_port("%38")), error::invalid_port);
}

TEST(detail_authority, check_authority_gives_the_ends_of_the_parts) {
    using ends = std::tuple<std::size_t, std::size_t, std::size_t, std::size_t, host_kind>;
    const auto check = [](std::string_view text) -> uripp::result<ends> {
        return uripp::detail::check_authority(text, 2, uripp::detail::scan_authority(text, 2, true))
            .transform([](const uripp::detail::authority_ends& e) -> ends {
                return {e.user_end, e.host_begin, e.host_end, e.end, e.kind};
            });
    };
    EXPECT_EQ(check("//u:p@h:80/x"), (ends{3, 6, 7, 10, host_kind::name}));
    EXPECT_EQ(check("//u@h/"), (ends{3, 4, 5, 5, host_kind::name}));
    EXPECT_EQ(check("//1.2.3.4"), (ends{2, 2, 9, 9, host_kind::ipv4}));
    EXPECT_EQ(check("//[::1]:8"), (ends{2, 2, 7, 9, host_kind::ipv6}));
    EXPECT_EQ(check("//"), (ends{2, 2, 2, 2, host_kind::name}));
}

TEST(detail_authority, check_authority_checks_userinfo_host_and_port_in_order) {
    const auto check = [](std::string_view text) -> std::optional<error> {
        return error_of(uripp::detail::check_authority(text, 2, uripp::detail::scan_authority(text, 2, true)));
    };
    EXPECT_EQ(check("//u v@h"), error::invalid_character);
    EXPECT_EQ(check("//h%zz"), error::invalid_percent_encoding);
    EXPECT_EQ(check("//[::1"), error::invalid_ip_literal);
    EXPECT_EQ(check("//u@[::1]x"), error::invalid_character);
    EXPECT_EQ(check("//h:8a/"), error::invalid_port);
    EXPECT_EQ(check("//%zz@[x]:y"), error::invalid_percent_encoding);
    EXPECT_EQ(check("//u@[x]:y"), error::invalid_ip_literal);
}

TEST(detail_authority, split_authority_gives_the_ranges_of_the_parts) {
    using uripp::detail::authority_split;
    using uripp::detail::split_authority;
    const auto range = [](std::size_t begin, std::size_t end) -> text_range {
        return text_range{.begin = begin, .end = end};
    };
    const auto split = [](std::string_view value) -> authority_split {
        const auto parts = split_authority(value);
        EXPECT_TRUE(parts.has_value()) << value;
        return parts.value_or(authority_split{});
    };

    const authority_split full = split("u:p@h:80");
    EXPECT_EQ(full.user, range(0, 1));
    EXPECT_EQ(full.password, range(2, 3));
    EXPECT_EQ(full.host, range(4, 5));
    EXPECT_EQ(full.port, range(6, 8));

    const authority_split bare = split("h");
    EXPECT_FALSE(bare.user.has_value());
    EXPECT_FALSE(bare.password.has_value());
    EXPECT_EQ(bare.host, range(0, 1));
    EXPECT_FALSE(bare.port.has_value());

    const authority_split empty_parts = split(":@:");
    EXPECT_EQ(empty_parts.user, range(0, 0));
    EXPECT_EQ(empty_parts.password, range(1, 1));
    EXPECT_EQ(empty_parts.host, range(2, 2));
    EXPECT_EQ(empty_parts.port, range(3, 3));

    const authority_split ipv6 = split("u@[::1]:");
    EXPECT_EQ(ipv6.user, range(0, 1));
    EXPECT_FALSE(ipv6.password.has_value());
    EXPECT_EQ(ipv6.host, range(2, 7));
    EXPECT_EQ(ipv6.port, range(8, 8));

    EXPECT_EQ(split("").host, range(0, 0));
}

/// Splits `authority`, which has no '/', '?' or '#', and parses it in a URI: both must fail alike, or give the same
/// parts. Whether it split.
auto split_agrees_with_parsing(std::string_view authority) -> bool {
    SCOPED_TRACE(authority);
    const std::string text = "s://" + std::string{authority} + "/p";
    const auto table = parse_offsets(text);
    const auto parts = uripp::detail::split_authority(authority);
    EXPECT_EQ(error_of(parts), error_of(table));
    if (!table || !parts) {
        return false;
    }
    const auto shifted = [](const auto& range) -> std::optional<text_range> {
        return text_range{.begin = range.begin + 4, .end = range.end + 4};
    };
    const auto expected = [&](component c) -> std::optional<text_range> {
        if (!table->has(c, text.size())) {
            return std::nullopt;
        }
        return table->range(c, text.size());
    };
    EXPECT_EQ(parts->user.and_then(shifted), expected(component::user));
    EXPECT_EQ(parts->password.and_then(shifted), expected(component::password));
    EXPECT_EQ(shifted(parts->host), expected(component::host));
    EXPECT_EQ(parts->port.and_then(shifted), expected(component::port));
    return true;
}

TEST(detail_authority, split_authority_agrees_with_parsing) {
    for (const std::string_view authority :
        {"", "h", "u@h", "u:p@h", ":@", "h:", "h:8", "[::1]", "u:p:q@[v1.x]:1", "1.2.3.4:80", "%41@%42"}) {
        EXPECT_TRUE(split_agrees_with_parsing(authority)) << authority;
    }
}

TEST(detail_authority, split_authority_agrees_with_parsing_on_generated_values) {
    std::vector<std::string> tokens;
    for (const char c : std::string_view{"u:@h[]1v.%2F "}) {
        tokens.emplace_back(1, c);
    }
    tokens.emplace_back("::1");
    std::size_t splits = 0;
    for (const std::string& authority : uripp_test::random_texts(tokens, 8, 30'000)) {
        if (split_agrees_with_parsing(authority)) {
            ++splits;
        }
    }
    EXPECT_GT(splits, 1000U);
}

TEST(detail_authority, split_authority_fails_as_validation_does) {
    using uripp::detail::split_authority;
    for (const std::string_view value : {"h/x", "h?x", "u/v@h", "h:x", "[::1", "u@h@x", "[::1]x"}) {
        EXPECT_EQ(error_of(split_authority(value)), error_of(validate_component(component::authority, value))) << value;
        EXPECT_FALSE(split_authority(value).has_value()) << value;
    }
}

} // namespace
