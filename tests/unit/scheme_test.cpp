#include "uripp/scheme.hpp"
#include "uripp/types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using uripp::scheme_info;
using uripp::scheme_table;

// Projections of an optional scheme_info, so that no test dereferences it (bugprone-unchecked-optional-access).

auto port_of(const std::optional<scheme_info>& info) -> std::optional<std::uint16_t> {
    return info.and_then([](const scheme_info& i) -> std::optional<std::uint16_t> { return i.default_port; });
}

auto slash_of(const std::optional<scheme_info>& info) -> std::optional<bool> {
    return info.transform([](const scheme_info& i) -> bool { return i.empty_path_as_slash; });
}

TEST(scheme, builtin_schemes_and_default_ports) {
    const std::array<std::pair<std::string_view, std::uint16_t>, 5> ports{
        {{"ftp", 21}, {"http", 80}, {"https", 443}, {"ws", 80}, {"wss", 443}}};
    for (const auto& [scheme, port] : ports) {
        SCOPED_TRACE(scheme);
        const std::optional<scheme_info> info = uripp::builtin_scheme(scheme);
        EXPECT_EQ(port_of(info), port);
        EXPECT_EQ(slash_of(info), scheme != "ftp");
        EXPECT_EQ(uripp::default_port(scheme), port);
    }
    EXPECT_EQ(uripp::default_port("HtTpS"), std::uint16_t{443});
    EXPECT_EQ(uripp::default_port("foo"), std::nullopt);
    EXPECT_EQ(uripp::default_port("http2"), std::nullopt);
    EXPECT_EQ(uripp::default_port(""), std::nullopt);
    EXPECT_FALSE(uripp::builtin_scheme("file").has_value());
}

TEST(scheme, builtin_table_matches_the_builtin_schemes) {
    const scheme_table empty;
    EXPECT_FALSE(empty.find("http").has_value());
    const scheme_table table = scheme_table::builtin();
    for (const std::string_view scheme : {"ftp", "http", "https", "ws", "wss"}) {
        EXPECT_EQ(port_of(table.find(scheme)), uripp::default_port(scheme));
        EXPECT_EQ(slash_of(table.find(scheme)), slash_of(uripp::builtin_scheme(scheme)));
    }
}

TEST(scheme, set_and_erase_ignore_case) {
    scheme_table table = scheme_table::builtin();
    table.set("LDAP", {.default_port = std::uint16_t{389}});
    EXPECT_EQ(table.default_port("ldap"), std::uint16_t{389});
    EXPECT_EQ(slash_of(table.find("ldap")), std::optional{false});
    table.set("Http", {.default_port = std::uint16_t{8080}, .empty_path_as_slash = false});
    EXPECT_EQ(table.default_port("HTTP"), std::uint16_t{8080});
    EXPECT_EQ(slash_of(table.find("http")), std::optional{false});
    table.set("urn", {});
    EXPECT_TRUE(table.find("urn").has_value());
    EXPECT_EQ(table.default_port("urn"), std::nullopt);

    EXPECT_TRUE(table.erase("WSS"));
    EXPECT_FALSE(table.erase("wss"));
    EXPECT_FALSE(table.find("wss").has_value());
    // "Http" replaced the entry of "http" instead of adding one, so one erase leaves none.
    EXPECT_TRUE(table.erase("hTTp"));
    EXPECT_FALSE(table.find("http").has_value());
    EXPECT_EQ(table.default_port("HTTPS"), std::uint16_t{443});
}

TEST(scheme, a_copy_is_independent) {
    scheme_table table = scheme_table::builtin();
    const scheme_table original = table;
    table.set("ldap", {.default_port = std::uint16_t{389}});
    table.set("http", {.default_port = std::uint16_t{8080}});
    EXPECT_TRUE(table.erase("wss"));
    EXPECT_EQ(original.default_port("http"), std::uint16_t{80});
    EXPECT_FALSE(original.find("ldap").has_value());
    EXPECT_TRUE(original.find("wss").has_value());
}

} // namespace
