// Each group of checks is a constexpr function that runs twice: in a static_assert, in constant evaluation, and in a
// test, at run time. A failing check calls a function that is not constexpr, so the compiler stops at that check.

#include "test_support.hpp"
#include "uripp.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/ip_format.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/part_tables.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

namespace {

using uripp::charset;
using uripp::error;
using uripp_test::text_of;

auto check_failed(const char* expression) -> void { ADD_FAILURE() << "check failed: " << expression; }

#define CHECK(...)                                                                                                     \
    do {                                                                                                               \
        if (!(__VA_ARGS__)) {                                                                                          \
            check_failed(#__VA_ARGS__);                                                                                \
            return false;                                                                                              \
        }                                                                                                              \
    } while (false)

template <class T> constexpr auto fails_with(const uripp::result<T>& r, error e) -> bool {
    return !r && r.error() == e;
}

constexpr auto check_error_reporting() -> bool {
    CHECK(uripp::max_length == 2'147'483'647);
    CHECK(static_cast<int>(error::input_too_long) == 1 && static_cast<int>(error::base_not_uri) == 14);
    CHECK(static_cast<int>(error::missing_leading_slash) == 15 && static_cast<int>(error::no_space) == 16);
    const uripp::result<int> value = 3;
    CHECK(value.has_value() && *value == 3);
    const uripp::result<int> failed = std::unexpected{error::result_too_long};
    CHECK(fails_with(failed, error::result_too_long));
    CHECK(!fails_with(failed, error::input_too_long));
    const uripp::result<void> failed_void = std::unexpected{error::base_not_uri};
    CHECK(fails_with(failed_void, error::base_not_uri));
    return true;
}

static_assert(check_error_reporting());

TEST(constexpr_test, error_reporting) { EXPECT_TRUE(check_error_reporting()); }

constexpr auto check_charsets() -> bool {
    constexpr charset empty;
    CHECK(!empty.contains('a') && !empty.contains('\0') && !empty.contains('\xFF'));
    constexpr charset ab{"ab"};
    constexpr charset bc{"bc"};
    CHECK((ab | bc) == charset{"abc"});
    CHECK((ab - bc) == charset{"a"});
    CHECK(ab != bc);
    CHECK(charset{"\xFF"}.contains('\xFF'));
    CHECK(charset{std::string_view{"\0", 1}}.contains('\0'));

    CHECK(uripp::unreserved_chars.contains('~') && !uripp::unreserved_chars.contains('%'));
    CHECK(uripp::gen_delim_chars.contains('[') && !uripp::gen_delim_chars.contains('!'));
    CHECK(uripp::sub_delim_chars.contains('=') && !uripp::sub_delim_chars.contains(':'));
    CHECK(uripp::pchars.contains('@') && !uripp::pchars.contains('/'));
    CHECK(uripp::userinfo_chars.contains(':') && !uripp::userinfo_chars.contains('@'));
    CHECK(!uripp::user_chars.contains(':'));
    CHECK(uripp::password_chars.contains(':'));
    CHECK(uripp::host_name_chars.contains('!') && !uripp::host_name_chars.contains(':'));
    CHECK(uripp::path_chars.contains('/') && !uripp::path_chars.contains('?'));
    CHECK(!uripp::segment_chars.contains('/'));
    CHECK(uripp::query_chars.contains('?') && !uripp::query_chars.contains('#'));
    CHECK(!uripp::param_chars.contains('&') && !uripp::param_chars.contains('=') && !uripp::param_chars.contains('+'));
    CHECK(uripp::fragment_chars.contains('?') && !uripp::fragment_chars.contains('#'));
    CHECK(uripp::alpha_chars.contains('Z') && !uripp::alpha_chars.contains('0'));
    CHECK(uripp::digit_chars.contains('9') && !uripp::digit_chars.contains('a'));
    CHECK(uripp::hexdig_chars.contains('f') && !uripp::hexdig_chars.contains('g'));
    CHECK(uripp::scheme_chars.contains('+') && !uripp::scheme_chars.contains('_'));
    CHECK(!uripp::segment_nc_chars.contains(':') && uripp::segment_nc_chars.contains('@'));
    CHECK(uripp::ipvfuture_chars.contains(':') && !uripp::ipvfuture_chars.contains('%'));
    CHECK(uripp::detail::is_forbidden_in_decoded_host('\0') && uripp::detail::is_forbidden_in_decoded_host(' '));
    CHECK(uripp::detail::is_forbidden_in_decoded_host('\x7F') && !uripp::detail::is_forbidden_in_decoded_host('a'));
    return true;
}

static_assert(check_charsets());

TEST(constexpr_test, charsets) { EXPECT_TRUE(check_charsets()); }

constexpr auto check_validation() -> bool {
    CHECK(uripp::validate("a%2Fb", uripp::path_chars).has_value());
    CHECK(uripp::validate("", charset{}).has_value());
    CHECK(fails_with(uripp::validate("a%2Fb?", uripp::path_chars), error::invalid_character));
    CHECK(fails_with(uripp::validate("a%2", uripp::path_chars), error::invalid_percent_encoding));
    CHECK(fails_with(uripp::validate("%", charset{"%"}), error::invalid_percent_encoding));

    using uripp::detail::skip_allowed;
    CHECK(skip_allowed("abc/def", 0, uripp::segment_chars) == 3U);
    CHECK(skip_allowed("abc/def", 4, uripp::segment_chars) == 7U);
    CHECK(skip_allowed("%41%42x", 0, charset{}) == 6U);
    CHECK(fails_with(skip_allowed("ab%zz", 1, uripp::segment_chars), error::invalid_percent_encoding));

    using uripp::detail::decode_at;
    const auto encoded = decode_at("x%2fy", 1, false);
    CHECK(encoded.value == '/' && encoded.next == 4 && encoded.from_percent);
    const auto plus = decode_at("+", 0, true);
    CHECK(plus.value == ' ' && plus.next == 1 && !plus.from_percent);
    const auto invalid = decode_at("%4", 0, false);
    CHECK(invalid.value == '%' && invalid.next == 1 && !invalid.from_percent);

    using uripp::detail::encoded_length;
    CHECK(encoded_length("a b", uripp::unreserved_chars, false) == 5U);
    CHECK(encoded_length("a+b c", uripp::query_chars, true) == 7U);

    using uripp::detail::decoded_equals;
    CHECK(decoded_equals("a%2Bb", "A+B", false, true));
    CHECK(!decoded_equals("a%2Bb", "A+B", false, false));
    CHECK(decoded_equals("a+b", "a b", true, false));
    CHECK(!decoded_equals("%zz", "%zz", false, false));
    return true;
}

static_assert(check_validation());

TEST(constexpr_test, validation_and_decoding) { EXPECT_TRUE(check_validation()); }

constexpr auto check_buffer_encoding() -> bool {
    std::array<char, 8> out{'?', '?', '?', '?', '?', '?', '?', '?'};
    CHECK(uripp::encode(out, "a b", uripp::path_chars) == 5U);
    CHECK(text_of(out) == "a%20b???");
    CHECK(fails_with(uripp::encode(std::span{out}.first(4), "a b+", uripp::path_chars), error::no_space));
    CHECK(text_of(out) == "a%20b???");
    CHECK(uripp::encode(out, "a b+c", uripp::param_chars, {.space_as_plus = true}) == 7U);
    CHECK(text_of(out) == "a+b%2Bc?");
    CHECK(uripp::encode(std::span<char>{}, "", uripp::path_chars) == 0U);
    CHECK(uripp::encoded_size("a b", uripp::path_chars) == 5U);
    CHECK(uripp::encoded_size("a b+c", uripp::param_chars, {.space_as_plus = true}) == 7U);

    using uripp::detail::saturating_encoded_length;
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    CHECK(saturating_encoded_length(largest - 2, 1) == largest && saturating_encoded_length(largest - 1, 1) == largest);
    return true;
}

static_assert(check_buffer_encoding());

TEST(constexpr_test, buffer_encoding) { EXPECT_TRUE(check_buffer_encoding()); }

constexpr auto check_buffer_decoding() -> bool {
    std::array<char, 8> out{'?', '?', '?', '?', '?', '?', '?', '?'};
    CHECK(uripp::decode(out, "a%20b+c", {.plus_as_space = true}) == 5U);
    CHECK(text_of(out) == "a b c???");
    CHECK(fails_with(uripp::decode(std::span{out}.first(2), "x%20y"), error::no_space));
    CHECK(fails_with(uripp::decode(out, "x%2"), error::invalid_percent_encoding));
    CHECK(text_of(out) == "a b c???");
    CHECK(uripp::decode(std::span<char>{}, "") == 0U);

    std::array<char, 5> in_place{'a', '%', '2', '0', 'b'};
    CHECK(uripp::decode(in_place, text_of(in_place)) == 3U);
    CHECK(text_of(in_place) == "a b0b");

    CHECK(uripp::decoded_size("a%20b") == 3U);
    CHECK(fails_with(uripp::decoded_size("a%2"), error::invalid_percent_encoding));

    using namespace uripp::detail;
    const decoded_measure measure = measure_decoded("a%2%41");
    CHECK(measure.length == 4 && !measure.valid);
    std::array<char, 4> raw{};
    CHECK(decode_into(raw.data(), "a%2%41", false) == raw.data() + raw.size());
    CHECK(text_of(raw) == "a%2A");
    return true;
}

static_assert(check_buffer_decoding());

TEST(constexpr_test, buffer_decoding) { EXPECT_TRUE(check_buffer_decoding()); }

constexpr auto check_decoded_comparison() -> bool {
    CHECK(uripp::decoded_equals("caf%C3%A9", "caf\xC3\xA9"));
    CHECK(uripp::decoded_equals("a%2Fb", "a/b"));
    CHECK(!uripp::decoded_equals("a+b", "a b") && uripp::decoded_equals("a+b", "a b", {.plus_as_space = true}));
    CHECK(uripp::decoded_iequals("%55sers", "users") && !uripp::decoded_equals("%55sers", "users"));
    CHECK(!uripp::decoded_equals("%zz", "%zz") && !uripp::decoded_iequals("%zz", "%ZZ"));
    return true;
}

static_assert(check_decoded_comparison());

TEST(constexpr_test, decoded_comparison) { EXPECT_TRUE(check_decoded_comparison()); }

constexpr auto check_ascii_and_hex() -> bool {
    using namespace uripp::detail;
    CHECK(ascii_to_lower('A') == 'a' && ascii_to_lower('z') == 'z' && ascii_to_lower('@') == '@');
    CHECK(ascii_to_lower('[') == '[');
    CHECK(ascii_to_upper('a') == 'A' && ascii_to_upper('Z') == 'Z' && ascii_to_upper('`') == '`');
    CHECK(ascii_to_upper('{') == '{');
    CHECK(ascii_iequals("HTTP", "http") && !ascii_iequals("http", "https") && !ascii_iequals("@", "`"));
    CHECK(hex_value('0') == 0 && hex_value('9') == 9 && hex_value('a') == 10 && hex_value('F') == 15);
    CHECK(hex_value('g') == -1 && hex_value('/') == -1 && hex_value('\xFF') == -1);
    CHECK(hex_upper(0) == '0' && hex_upper(10) == 'A' && hex_upper(15) == 'F');
    CHECK(find_char("a/b/", '/') == 1 && find_char("a/b/", '/', 2) == 3);
    CHECK(find_char("a/b/", '/', 4) == std::string_view::npos && find_char("a/b/", '/', 9) == std::string_view::npos);
    constexpr std::string_view text = "http://h/a/b";
    CHECK(find_char(text.substr(8), '/', 1) == 2);
    return true;
}

static_assert(check_ascii_and_hex());

TEST(constexpr_test, ascii_and_hex) { EXPECT_TRUE(check_ascii_and_hex()); }

constexpr auto check_address_types() -> bool {
    using uripp::ipv4_address;
    using uripp::ipv6_address;
    constexpr ipv4_address loopback{std::uint32_t{0x7F000001}};
    CHECK(loopback.to_bytes() == std::array<std::uint8_t, 4>{127, 0, 0, 1});
    CHECK(loopback.to_uint() == 0x7F000001U);
    CHECK(loopback == ipv4_address{std::array<std::uint8_t, 4>{127, 0, 0, 1}});
    CHECK((ipv4_address{} <=> loopback) == std::strong_ordering::less);
    CHECK(ipv4_address{}.to_uint() == 0);

    std::array<std::uint8_t, 16> one{};
    one[15] = 1;
    CHECK(ipv6_address{one}.to_bytes() == one);
    CHECK(ipv6_address{} < ipv6_address{one});
    CHECK(ipv6_address{one} == ipv6_address{one});

    std::array<std::uint8_t, 16> mapped{};
    mapped[10] = 0xFF;
    mapped[11] = 0xFF;
    mapped[12] = 127;
    mapped[15] = 1;
    CHECK(ipv6_address{loopback}.to_bytes() == mapped);
    return true;
}

static_assert(check_address_types());

TEST(constexpr_test, address_types) { EXPECT_TRUE(check_address_types()); }

constexpr auto check_address_predicates() -> bool {
    using uripp::ipv4_address;
    using uripp::ipv6_address;
    CHECK(ipv4_address::any() == ipv4_address{} && ipv4_address::any().is_unspecified());
    CHECK(ipv4_address::loopback().to_uint() == 0x7F000001U && ipv4_address::loopback().is_loopback());
    CHECK(ipv4_address::broadcast().to_uint() == 0xFFFFFFFFU && !ipv4_address::broadcast().is_multicast());
    CHECK(ipv4_address{std::uint32_t{0x7FFFFFFF}}.is_loopback() &&
        !ipv4_address{std::uint32_t{0x80000000}}.is_loopback());
    CHECK(ipv4_address{std::uint32_t{0xE0000000}}.is_multicast() &&
        ipv4_address{std::uint32_t{0xEFFFFFFF}}.is_multicast());
    CHECK(!ipv4_address{std::uint32_t{0xDFFFFFFF}}.is_multicast() &&
        !ipv4_address{std::uint32_t{0xF0000000}}.is_multicast());
    CHECK(!ipv4_address{std::uint32_t{1}}.is_unspecified());

    CHECK(ipv6_address::loopback().is_loopback() && !ipv6_address::loopback().is_unspecified());
    CHECK(ipv6_address{}.is_unspecified() && !ipv6_address{}.is_loopback() && !ipv6_address{}.is_v4_mapped());
    const ipv6_address mapped_loopback{ipv4_address::loopback()};
    CHECK(mapped_loopback.is_v4_mapped() && !mapped_loopback.is_loopback());
    const ipv6_address mapped_any{ipv4_address::any()};
    CHECK(mapped_any.is_v4_mapped() && !mapped_any.is_unspecified());
    return true;
}

static_assert(check_address_predicates());

TEST(constexpr_test, address_predicates) { EXPECT_TRUE(check_address_predicates()); }

constexpr auto check_address_text_parsing() -> bool {
    using uripp::ipv4_address;
    using uripp::ipv6_address;
    using uripp::parse_ipv4_address;
    using uripp::parse_ipv6_address;
    CHECK(parse_ipv4_address("192.0.2.1") == ipv4_address{std::uint32_t{0xC0000201}});
    CHECK(parse_ipv4_address("255.255.255.255") == ipv4_address::broadcast());
    CHECK(fails_with(parse_ipv4_address("1.2.3.04"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv4_address("::1"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv4_address(""), error::invalid_ip_literal));

    CHECK(parse_ipv6_address("::1") == ipv6_address::loopback());
    CHECK(parse_ipv6_address("::FFFF:192.0.2.1") == ipv6_address{ipv4_address{std::uint32_t{0xC0000201}}});
    CHECK(fails_with(parse_ipv6_address("[::1]"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6_address("192.0.2.1"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6_address("fe80::1%eth0"), error::invalid_ip_literal));
    const uripp::result<ipv6_address> mapped = parse_ipv6_address("::ffff:127.0.0.1");
    CHECK(mapped.has_value() && mapped->is_v4_mapped() && !mapped->is_loopback());
    return true;
}

static_assert(check_address_text_parsing());

TEST(constexpr_test, address_text_parsing) { EXPECT_TRUE(check_address_text_parsing()); }

constexpr auto check_ip_parsing() -> bool {
    using namespace uripp::detail;
    CHECK(parse_ipv4("192.0.2.1") == std::array<std::uint8_t, 4>{192, 0, 2, 1});
    CHECK(!parse_ipv4("1.2.3.04").has_value());
    CHECK(!parse_ipv4("0x7f.1").has_value());

    std::array<std::uint8_t, 16> mapped{};
    mapped[10] = 0xFF;
    mapped[11] = 0xFF;
    mapped[12] = 192;
    mapped[15] = 1;
    CHECK(parse_ipv6("::ffff:192.0.0.1") == mapped);
    CHECK(is_v4_mapped(mapped) && !is_v4_mapped(std::array<std::uint8_t, 16>{}));
    CHECK(parse_ipv6("::") == std::array<std::uint8_t, 16>{});
    CHECK(parse_ipv6("1:2:3:4:5:6:7:8").has_value());
    CHECK(fails_with(parse_ipv6("1::2::3"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("::1.2.3.256"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("1:2"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("fe80::1%25eth0"), error::invalid_ip_literal));

    const auto future = parse_ipvfuture("vF.a:b");
    CHECK(future.has_value() && future->version == "F" && future->address == "a:b");
    CHECK(fails_with(parse_ipvfuture("v1."), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipvfuture("x1.a"), error::invalid_ip_literal));

    CHECK(host_address_kind("2001:DB8::1") == uripp::host_kind::ipv6);
    CHECK(host_address_kind("192.0.2.1") == uripp::host_kind::ipv4);
    CHECK(host_address_kind("va.gov") == uripp::host_kind::name && host_address_kind("") == uripp::host_kind::name);
    CHECK(host_address_kind("[::1]") == uripp::host_kind::name);
    return true;
}

static_assert(check_ip_parsing());

TEST(constexpr_test, ip_parsing) { EXPECT_TRUE(check_ip_parsing()); }

using uripp::grammar;
using uripp::host_kind;
using uripp::detail::component;
using uripp::detail::parse_offsets;

/// The component of `text` when it exists, or `missing` when it does not.
constexpr auto component_or(std::string_view text, component c, std::string_view missing = "<none>")
    -> std::string_view {
    const auto table = parse_offsets(text);
    if (!table) {
        return "<error>";
    }
    return table->has(c, text.size()) ? table->slice(c, text) : missing;
}

constexpr auto check_parsing() -> bool {
    constexpr std::string_view text = "https://user:pw@example.com:8443/a/b?x=1#top";
    constexpr auto table = parse_offsets(text);
    CHECK(table.has_value());
    CHECK(table->slice(component::scheme, text) == "https");
    CHECK(table->slice(component::authority, text) == "user:pw@example.com:8443");
    CHECK(table->slice(component::userinfo, text) == "user:pw");
    CHECK(table->slice(component::user, text) == "user");
    CHECK(table->slice(component::password, text) == "pw");
    CHECK(table->slice(component::host, text) == "example.com");
    CHECK(table->slice(component::port, text) == "8443");
    CHECK(table->slice(component::path, text) == "/a/b");
    CHECK(table->slice(component::query, text) == "x=1");
    CHECK(table->slice(component::fragment, text) == "top");
    CHECK(table->host_kind() == host_kind::name);
    CHECK(table->range(component::port, text.size()) == uripp::detail::text_range{.begin = 28, .end = 32});

    CHECK(component_or("http://a/?", component::query).empty());
    CHECK(component_or("http://a/", component::query) == "<none>");
    CHECK(component_or("mailto:a@example.org", component::path) == "a@example.org");
    CHECK(component_or("mailto:a@example.org", component::host) == "<none>");
    CHECK(parse_offsets("//10.0.0.1")->host_kind() == host_kind::ipv4);
    CHECK(parse_offsets("//0x7f.1")->host_kind() == host_kind::name);
    CHECK(parse_offsets("//[::1]:80")->host_kind() == host_kind::ipv6);
    CHECK(parse_offsets("//[v1.x]")->host_kind() == host_kind::ipvfuture);
    CHECK(parse_offsets("a:b")->host_kind() == host_kind::none);
    CHECK(parse_offsets("") == uripp::detail::offset_table{});

    CHECK(fails_with(parse_offsets("1a:b"), error::colon_in_first_segment));
    CHECK(fails_with(parse_offsets("ab cd:e", grammar::uri), error::missing_scheme));
    CHECK(fails_with(parse_offsets("a:b", grammar::relative_ref), error::scheme_not_allowed));
    CHECK(fails_with(parse_offsets("http://a/b#c", grammar::absolute_uri), error::fragment_not_allowed));
    CHECK(fails_with(parse_offsets("//h:x y@z"), error::invalid_character));
    CHECK(fails_with(parse_offsets("http://h:8%30/"), error::invalid_port));
    CHECK(fails_with(parse_offsets("http://[fe80::1%25eth0]/"), error::invalid_ip_literal));
    CHECK(fails_with(parse_offsets("http://[::1]x/"), error::invalid_character));
    CHECK(fails_with(parse_offsets("a%2"), error::invalid_percent_encoding));
    CHECK(fails_with(parse_offsets("abcd", grammar::uri_reference, 3), error::input_too_long));

    CHECK(uripp::detail::to_offset(uripp::max_length, error::input_too_long) == std::uint32_t{2'147'483'647});
    CHECK(fails_with(uripp::detail::to_offset(uripp::max_length + 1, error::result_too_long), error::result_too_long));
    return true;
}

static_assert(check_parsing());

TEST(constexpr_test, parsing) { EXPECT_TRUE(check_parsing()); }

constexpr auto check_component_validation() -> bool {
    using uripp::detail::legality_prefix;
    using uripp::detail::validate_component;
    CHECK(validate_component(component::scheme, "a+b").has_value());
    CHECK(fails_with(validate_component(component::scheme, ""), error::missing_scheme));
    CHECK(validate_component(component::authority, "u@[::1]:80").has_value());
    CHECK(fails_with(validate_component(component::authority, "h/x"), error::invalid_character));
    CHECK(fails_with(validate_component(component::user, "u:p"), error::invalid_character));
    CHECK(fails_with(validate_component(component::host, "[::1"), error::invalid_ip_literal));
    CHECK(fails_with(validate_component(component::port, "8a"), error::invalid_port));
    CHECK(validate_component(component::path, "//a:b").has_value());
    CHECK(fails_with(validate_component(component::query, "a#"), error::invalid_character));

    CHECK(legality_prefix(true, true, "a") == "/");
    CHECK(legality_prefix(true, false, "//a") == "/.");
    CHECK(legality_prefix(false, false, "a:b") == "./");
    CHECK(legality_prefix(false, false, "a/b:c").empty());
    return true;
}

static_assert(check_component_validation());

TEST(constexpr_test, component_validation) { EXPECT_TRUE(check_component_validation()); }

constexpr auto check_segments_and_params() -> bool {
    constexpr std::string_view text = "http://h/a/b%2F//c?a=1&b&a=3&A=4#f";
    const auto table = parse_offsets(text);
    CHECK(table.has_value());

    const auto segments = uripp::detail::access::construct<uripp::segments_view>(table->slice(component::path, text));
    CHECK(segments.is_absolute());
    CHECK(segments.size() == 4);
    CHECK(segments[1] == "b%2F");
    CHECK(segments[2].empty() && segments[2].data() == text.data() + 16);
    std::size_t count = 0;
    for (const std::string_view segment : segments) {
        CHECK(count != 3 || segment == "c");
        ++count;
    }
    CHECK(count == 4);

    const auto params = uripp::detail::access::construct<uripp::params_view>(
        table->slice(component::query, text), uripp::query_rules{.case_insensitive_keys = true});
    CHECK(params.size() == 4);
    CHECK(params[1].key() == "b" && !params[1].has_value());
    CHECK(params.find("A")->value() == "1");
    CHECK(params.contains("b") && !params.contains("c"));
    std::size_t matches = 0;
    for (const uripp::param_view param : params.find_all("a")) {
        CHECK(param.key() == "a" || param.key() == "A");
        ++matches;
    }
    CHECK(matches == 3);
    return true;
}

static_assert(check_segments_and_params());

TEST(constexpr_test, segments_and_params) { EXPECT_TRUE(check_segments_and_params()); }

constexpr auto check_backward_iteration() -> bool {
    constexpr std::string_view path = "/a/b%2F//c";
    const auto segments = uripp::detail::access::construct<uripp::segments_view>(path);
    CHECK(segments.front() == "a" && segments.front().data() == path.data() + 1);
    CHECK(segments.back() == "c" && segments.back().data() == path.data() + 9);
    auto it = segments.end();
    --it;
    it--;
    CHECK(it->empty() && it->data() == path.data() + 8);
    std::size_t steps = 0;
    for (const std::string_view segment : segments | std::views::reverse) {
        CHECK(steps != 1 || segment.empty());
        CHECK(steps != 2 || segment == "b%2F");
        ++steps;
    }
    CHECK(steps == 4);
    CHECK(uripp::detail::access::construct<uripp::segments_view>("/a/b/").back().empty());

    const auto params = uripp::detail::access::construct<uripp::params_view>(
        "a=1&b&a=3&A=4", uripp::query_rules{.case_insensitive_keys = true});
    CHECK(params.find_last("a")->text() == "A=4");
    CHECK(params.find_last("b")->text() == "b" && !params.find_last("b")->has_value());
    CHECK(params.find_last("c") == params.end());
    CHECK(params.count("a") == 3 && params.count("b") == 1 && params.count("c") == 0);
    auto last = params.end();
    CHECK((--last)->text() == "A=4");
    CHECK((--last)->value() == "3");
    CHECK((--last)->key() == "b");
    CHECK(--last == params.begin());

    const auto semicolons = uripp::detail::access::construct<uripp::params_view>(
        "a=1;b=2", uripp::query_rules{.semicolon_separator = true});
    CHECK(std::ranges::prev(semicolons.end())->key() == "b");
    return true;
}

static_assert(check_backward_iteration());

TEST(constexpr_test, backward_iteration) { EXPECT_TRUE(check_backward_iteration()); }

constexpr auto check_part_parsing() -> bool {
    using namespace uripp::detail;
    constexpr std::string_view target = "/a/b?q=1";
    const auto origin_form = parse_origin_form_table(target);
    CHECK(origin_form.has_value());
    CHECK(origin_form->slice(component::path, target) == "/a/b");
    CHECK(origin_form->slice(component::query, target) == "q=1");
    CHECK(!origin_form->has(component::fragment, target.size()));
    CHECK(origin_form->range(component::fragment, target.size()) == text_range{.begin = 8, .end = 8});
    constexpr std::string_view evil = "//evil.com/x";
    CHECK(parse_origin_form_table(evil)->slice(component::path, evil) == evil);
    CHECK(!parse_origin_form_table(evil)->has(component::authority, evil.size()));
    CHECK(parse_origin_form_table("/a?")->has(component::query, 3));
    CHECK(origin_form_table{}.has(component::path, 0) && !origin_form_table{}.has(component::query, 0));
    CHECK(fails_with(parse_origin_form_table(""), error::missing_leading_slash));
    CHECK(fails_with(parse_origin_form_table("*"), error::missing_leading_slash));
    CHECK(fails_with(parse_origin_form_table("/a#f"), error::fragment_not_allowed));
    CHECK(fails_with(parse_origin_form_table("//[::1]/"), error::invalid_character));
    CHECK(fails_with(parse_origin_form_table("/a%zz"), error::invalid_percent_encoding));
    CHECK(fails_with(parse_origin_form_table("/abc", 3), error::input_too_long));

    constexpr std::string_view authority_text = "u:p@[::1]:443";
    const auto authority = parse_authority_table(authority_text);
    CHECK(authority.has_value() && authority->host_kind() == host_kind::ipv6);
    CHECK(authority->slice(component::authority, authority_text) == authority_text);
    CHECK(authority->slice(component::user, authority_text) == "u");
    CHECK(authority->slice(component::password, authority_text) == "p");
    CHECK(authority->slice(component::host, authority_text) == "[::1]");
    CHECK(authority->slice(component::port, authority_text) == "443");
    CHECK(!authority->has(component::path, authority_text.size()));
    CHECK(parse_authority_table("") == authority_table{});
    CHECK(authority_table{}.host_kind() == host_kind::name);
    CHECK(parse_authority_table("127.0.0.1:8080")->host_kind() == host_kind::ipv4);
    CHECK(!parse_authority_table("h")->has(component::port, 1) && parse_authority_table("h:")->has(component::port, 2));
    CHECK(fails_with(parse_authority_table("h/x"), error::invalid_character));
    CHECK(fails_with(parse_authority_table("[::1"), error::invalid_ip_literal));
    CHECK(fails_with(parse_authority_table("h:80/x"), error::invalid_port));
    CHECK(fails_with(parse_authority_table("h%zz"), error::invalid_percent_encoding));
    CHECK(fails_with(parse_authority_table("abc", 2), error::input_too_long));

    CHECK(check_path("a:b/c").has_value() && check_path("//a").has_value() && check_path("").has_value());
    CHECK(fails_with(check_path("a?b"), error::invalid_character));
    CHECK(fails_with(check_path("ab", 1), error::input_too_long));
    CHECK(check_query("a=1&b?c").has_value() && check_query("").has_value());
    CHECK(fails_with(check_query("a#b"), error::invalid_character));
    CHECK(fails_with(check_query("ab", 1), error::input_too_long));
    return true;
}

static_assert(check_part_parsing());

TEST(constexpr_test, part_parsing) { EXPECT_TRUE(check_part_parsing()); }

// 20 000-byte inputs within the default step limits

constexpr std::size_t long_length = 20'000;

/// `N` bytes: `prefix`, then whole copies of `unit`, then 'a' up to `suffix`, then `suffix`. It runs in a constant
/// evaluation of its own, so its steps do not count against the parse.
template <std::size_t N>
consteval auto make_text(std::string_view prefix, std::string_view unit, std::string_view suffix)
    -> std::array<char, N> {
    std::array<char, N> text{};
    std::size_t pos = 0;
    for (const char c : prefix) {
        text[pos++] = c;
    }
    const std::size_t body_end = N - suffix.size();
    while (body_end - pos >= unit.size()) {
        for (const char c : unit) {
            text[pos++] = c;
        }
    }
    while (pos < body_end) {
        text[pos++] = 'a';
    }
    for (const char c : suffix) {
        text[pos++] = c;
    }
    return text;
}

/// Whether `text` parses, and its component `c` is `size` bytes long.
template <std::size_t N>
constexpr auto parses_long(const std::array<char, N>& text, component c, std::size_t size) -> bool {
    const std::string_view view{text.data(), text.size()};
    const auto table = parse_offsets(view);
    CHECK(table.has_value());
    CHECK(table->slice(c, view).size() == size);
    return true;
}

constexpr auto long_path = make_text<long_length>("http://h/", "seg/", "");
constexpr auto long_encoded_path = make_text<long_length>("http://h/", "%41", "");
constexpr auto long_relative_path = make_text<long_length>("", "a", "");
constexpr auto long_scheme = make_text<long_length>("", "a", ":");
constexpr auto long_host = make_text<long_length>("http://", "a", "/");
constexpr auto long_userinfo = make_text<long_length>("http://u:", "p", "@h/");
constexpr auto long_ipvfuture = make_text<long_length>("http://[v1.", "a", "]/");
constexpr auto long_port = make_text<long_length>("http://h:", "1", "");
constexpr auto long_query = make_text<long_length>("http://h/?", "a=b&", "");
constexpr auto long_fragment = make_text<long_length>("http://h/#", "f", "");

// One static_assert per input: the step limit applies to each constant evaluation.
static_assert(parses_long(long_path, component::path, long_length - 8));
static_assert(parses_long(long_encoded_path, component::path, long_length - 8));
static_assert(parses_long(long_relative_path, component::path, long_length));
static_assert(parses_long(long_scheme, component::scheme, long_length - 1));
static_assert(parses_long(long_host, component::host, long_length - 8));
static_assert(parses_long(long_userinfo, component::userinfo, long_length - 10));
static_assert(parses_long(long_ipvfuture, component::host, long_length - 8));
static_assert(parses_long(long_port, component::port, long_length - 9));
static_assert(parses_long(long_query, component::query, long_length - 10));
static_assert(parses_long(long_fragment, component::fragment, long_length - 10));

TEST(constexpr_test, long_inputs) {
    EXPECT_TRUE(parses_long(long_path, component::path, long_length - 8));
    EXPECT_TRUE(parses_long(long_encoded_path, component::path, long_length - 8));
    EXPECT_TRUE(parses_long(long_relative_path, component::path, long_length));
    EXPECT_TRUE(parses_long(long_scheme, component::scheme, long_length - 1));
    EXPECT_TRUE(parses_long(long_host, component::host, long_length - 8));
    EXPECT_TRUE(parses_long(long_userinfo, component::userinfo, long_length - 10));
    EXPECT_TRUE(parses_long(long_ipvfuture, component::host, long_length - 8));
    EXPECT_TRUE(parses_long(long_port, component::port, long_length - 9));
    EXPECT_TRUE(parses_long(long_query, component::query, long_length - 10));
    EXPECT_TRUE(parses_long(long_fragment, component::fragment, long_length - 10));
}

using uripp::reference_kind;
using uripp::uri_view;
using namespace uripp::literals;

constexpr auto check_uri_view_parsing() -> bool {
    constexpr std::string_view text = "https://user:pw@example.com:8443/a/b?x=1#top";
    constexpr auto view = uripp::parse(text);
    CHECK(view.has_value());
    CHECK(view->text() == text && view->text().data() == text.data());
    CHECK(uripp::detail::access::offsets_of(*view) == *parse_offsets(text));
    CHECK(uripp::parse("a:b", grammar::uri).has_value());
    CHECK(uripp::parse("a:b", grammar::absolute_uri).has_value());
    CHECK(uripp::parse("//h/p", grammar::relative_ref).has_value());
    CHECK(fails_with(uripp::parse("//h/p", grammar::uri), error::missing_scheme));
    CHECK(fails_with(uripp::parse("a:b", grammar::relative_ref), error::scheme_not_allowed));
    CHECK(fails_with(uripp::parse("a:b#c", grammar::absolute_uri), error::fragment_not_allowed));
    CHECK(fails_with(uripp::parse("http://a b/"), error::invalid_character));
    CHECK(fails_with(uripp::parse("1a:b"), error::colon_in_first_segment));
    CHECK(fails_with(uripp::parse("abcd", grammar::uri_reference, {.max_input_length = 3}), error::input_too_long));
    CHECK(uri_view{} == *uripp::parse(""));
    return true;
}

static_assert(check_uri_view_parsing());

TEST(constexpr_test, uri_view_parsing) { EXPECT_TRUE(check_uri_view_parsing()); }

constexpr auto check_uri_view_components() -> bool {
    constexpr auto view = uripp::parse("https://user:pw@example.com:8443/a/b?x=1#top");
    CHECK(view.has_value());
    CHECK(view->has_scheme() && view->scheme() == "https");
    CHECK(view->has_authority() && view->authority() == "user:pw@example.com:8443");
    CHECK(view->has_userinfo() && view->userinfo() == "user:pw");
    CHECK(view->has_user() && view->user() == "user");
    CHECK(view->has_password() && view->password() == "pw");
    CHECK(view->has_host() && view->host() == "example.com");
    CHECK(view->has_port() && view->port() == "8443");
    CHECK(view->path() == "/a/b");
    CHECK(view->has_query() && view->query() == "x=1");
    CHECK(view->has_fragment() && view->fragment() == "top");

    constexpr auto empty_parts = uripp::parse("//@h:?#");
    CHECK(empty_parts->has_userinfo() && empty_parts->userinfo().empty() && !empty_parts->has_password());
    CHECK(empty_parts->has_port() && empty_parts->port().empty());
    CHECK(empty_parts->has_query() && empty_parts->query().empty());
    CHECK(empty_parts->has_fragment() && empty_parts->fragment().empty());
    constexpr auto missing_parts = uripp::parse("mailto:a@b");
    CHECK(!missing_parts->has_authority() && !missing_parts->has_host() && missing_parts->host().empty());
    CHECK(!missing_parts->has_query() && !missing_parts->has_fragment());

    CHECK(view->reference_kind() == reference_kind::uri);
    CHECK(uripp::parse("//h/p")->reference_kind() == reference_kind::network_path);
    CHECK(uripp::parse("/p")->reference_kind() == reference_kind::absolute_path);
    CHECK(uripp::parse("p")->reference_kind() == reference_kind::relative_path);
    CHECK(uri_view{}.reference_kind() == reference_kind::relative_path);

    CHECK(*uripp::parse("http://a/") == *uripp::parse("http://a/"));
    CHECK(*uripp::parse("HTTP://a/") != *uripp::parse("http://a/"));
    CHECK((*uripp::parse("HTTP://a/") <=> *uripp::parse("http://a/")) == std::strong_ordering::less);
    CHECK(*uripp::parse("/a") < *uripp::parse("a:b"));
    return true;
}

static_assert(check_uri_view_components());

TEST(constexpr_test, uri_view_components) { EXPECT_TRUE(check_uri_view_components()); }

using port = std::optional<std::uint16_t>;

constexpr auto port_is(const uripp::result<port>& r, port expected) -> bool { return r.has_value() && *r == expected; }

constexpr auto slash_is(const std::optional<uripp::scheme_info>& info, bool expected) -> bool {
    return info.has_value() && info->empty_path_as_slash == expected;
}

constexpr auto check_uri_view_ports() -> bool {
    CHECK(port_is(uripp::parse("http://h:0080/")->port_number(), port{80}));
    CHECK(port_is(uripp::parse("http://h:/")->port_number(), port{}));
    CHECK(port_is(uripp::parse("http://h/")->port_number(), port{}));
    CHECK(port_is(uripp::parse("http://h:65535/")->port_number(), port{65535}));
    CHECK(fails_with(uripp::parse("http://h:65536/")->port_number(), error::port_out_of_range));
    CHECK(fails_with(uripp::parse("http://h:9999999999999999999999/")->port_number(), error::port_out_of_range));
    CHECK(port_is(uripp::parse("HTTPS://h/")->effective_port(), port{443}));
    CHECK(port_is(uripp::parse("http://h:8080/")->effective_port(), port{8080}));
    CHECK(port_is(uripp::parse("foo://h/")->effective_port(), port{}));
    CHECK(fails_with(uripp::parse("http://h:65536/")->effective_port(), error::port_out_of_range));

    CHECK(uripp::default_port("WSS") == port{443});
    CHECK(uripp::default_port("ftp") == port{21});
    CHECK(uripp::default_port("file") == port{});
    CHECK(slash_is(uripp::builtin_scheme("http"), true));
    CHECK(slash_is(uripp::builtin_scheme("ftp"), false));
    CHECK(!uripp::builtin_scheme("mailto").has_value());
    return true;
}

static_assert(check_uri_view_ports());

TEST(constexpr_test, uri_view_ports) { EXPECT_TRUE(check_uri_view_ports()); }

constexpr auto check_uri_view_hosts() -> bool {
    constexpr auto ipv4 = uripp::parse("http://192.0.2.1/");
    CHECK(ipv4->host_kind() == host_kind::ipv4);
    CHECK(ipv4->host_ipv4() == uripp::ipv4_address{std::uint32_t{0xC0000201}});
    CHECK(!ipv4->host_ipv6().has_value() && !ipv4->host_ipvfuture().has_value());

    constexpr auto ipv6 = uripp::parse("http://[::1]:80/");
    std::array<std::uint8_t, 16> loopback{};
    loopback[15] = 1;
    CHECK(ipv6->host_kind() == host_kind::ipv6);
    CHECK(ipv6->host_ipv6() == uripp::ipv6_address{loopback});
    CHECK(ipv6->host_address() == "::1");
    CHECK(!ipv6->host_ipv4().has_value());

    constexpr auto future = uripp::parse("http://[v1F.a:b]/");
    CHECK(future->host_kind() == host_kind::ipvfuture);
    const std::optional<uripp::ipvfuture> parts = future->host_ipvfuture();
    CHECK(parts.has_value() && parts->version == "1F" && parts->address == "a:b");
    CHECK(future->host_address() == "v1F.a:b");

    CHECK(uripp::parse("http://0x7f.1/")->host_kind() == host_kind::name);
    CHECK(uripp::parse("http://0x7f.1/")->host_address() == "0x7f.1");
    CHECK(uripp::parse("a:b")->host_kind() == host_kind::none);
    return true;
}

static_assert(check_uri_view_hosts());

TEST(constexpr_test, uri_view_hosts) { EXPECT_TRUE(check_uri_view_hosts()); }

constexpr auto check_uri_view_segments_and_params() -> bool {
    constexpr auto view = uripp::parse("http://h/a/b%2F//c?a=1&b&a=3#f");
    CHECK(view->segments().size() == 4);
    CHECK(view->segments()[1] == "b%2F");
    CHECK(view->params().size() == 3);
    CHECK(view->params().find("b")->key() == "b" && !view->params().find("b")->has_value());
    CHECK(view->params({.semicolon_separator = true}).contains("a"));
    CHECK(view->params()[2].value() == "3");
    return true;
}

static_assert(check_uri_view_segments_and_params());

TEST(constexpr_test, uri_view_segments_and_params) { EXPECT_TRUE(check_uri_view_segments_and_params()); }

constexpr auto check_uri_literals() -> bool {
    constexpr uri_view absolute = "http://example.com:8080/a?b#c"_uri;
    CHECK(absolute.host() == "example.com" && port_is(absolute.port_number(), port{8080}));
    constexpr uri_view relative = "/api/v1"_uri;
    CHECK(relative.reference_kind() == reference_kind::absolute_path);
    CHECK("../x?y"_uri.reference_kind() == reference_kind::relative_path);
    CHECK(""_uri == uri_view{});
    // The same result as parsing the text, which also runs at run time when this group does.
    CHECK("foo://u@[v1.x]:/p?q#f"_uri == *uripp::parse("foo://u@[v1.x]:/p?q#f"));
    CHECK(uripp::detail::access::offsets_of("foo://u@[v1.x]:/p?q#f"_uri) == *parse_offsets("foo://u@[v1.x]:/p?q#f"));
    return true;
}

static_assert(check_uri_literals());

TEST(constexpr_test, uri_literals) { EXPECT_TRUE(check_uri_literals()); }

struct combinations_row {
    std::string_view text;
    std::string_view target;
    std::string_view host_and_port;
    std::string_view origin;
    std::string_view resource;
};

constexpr auto check_combinations() -> bool {
    constexpr std::array<combinations_row, 8> rows{{
        {.text = "http://u@h:8/p?q#f",
            .target = "/p?q",
            .host_and_port = "h:8",
            .origin = "http://u@h:8",
            .resource = "/p?q#f"},
        {.text = "http://h", .target = "", .host_and_port = "h", .origin = "http://h", .resource = ""},
        {.text = "http://h?q#f", .target = "?q", .host_and_port = "h", .origin = "http://h", .resource = "?q#f"},
        {.text = "http://[::1]:/a",
            .target = "/a",
            .host_and_port = "[::1]:",
            .origin = "http://[::1]:",
            .resource = "/a"},
        {.text = "//h/p", .target = "/p", .host_and_port = "h", .origin = "//h", .resource = "/p"},
        {.text = "file:///x", .target = "/x", .host_and_port = "", .origin = "file://", .resource = "/x"},
        {.text = "mailto:a@b?s#f", .target = "a@b?s", .host_and_port = "", .origin = "", .resource = "a@b?s#f"},
        {.text = "#f", .target = "", .host_and_port = "", .origin = "", .resource = "#f"},
    }};
    for (const combinations_row& r : rows) {
        const auto view = uripp::parse(r.text);
        CHECK(view.has_value());
        CHECK(view->target() == r.target && view->target().data() == view->path().data());
        CHECK(view->host_and_port() == r.host_and_port && view->host_and_port().data() == view->host().data());
        CHECK(view->origin() == r.origin && view->origin().data() == r.text.data());
        CHECK(view->resource() == r.resource && view->resource().data() == view->path().data());
    }
    CHECK("https://h:1/a?b#c"_uri.target() == "/a?b");
    return true;
}

static_assert(check_combinations());

TEST(constexpr_test, combinations) { EXPECT_TRUE(check_combinations()); }

constexpr auto check_scheme_comparison() -> bool {
    CHECK(uripp::parse("HTTPS://h/")->has_scheme("https"));
    CHECK(!uripp::parse("HTTPS://h/")->has_scheme("http"));
    CHECK(!uripp::parse("//h/")->has_scheme("http"));
    CHECK(uripp::parse("Svn+SSH://h/")->has_scheme("svn+ssh"));
    CHECK(!uripp::parse("http://h/")->has_scheme(""));
    CHECK("wss://h/"_uri.has_scheme("WSS"));
    return true;
}

static_assert(check_scheme_comparison());

TEST(constexpr_test, scheme_comparison) { EXPECT_TRUE(check_scheme_comparison()); }

constexpr auto check_part_entries() -> bool {
    using uripp::parse_authority;
    using uripp::parse_origin_form;
    using uripp::parse_path;
    using uripp::parse_query;

    CHECK(parse_origin_form("/")->path() == "/" && !parse_origin_form("/")->has_query());
    CHECK(parse_origin_form("/a/b?q=1")->path() == "/a/b" && parse_origin_form("/a/b?q=1")->query() == "q=1");
    CHECK(parse_origin_form("/a?")->has_query() && parse_origin_form("/a?")->query().empty());
    CHECK(parse_origin_form("/a?b?c")->path() == "/a" && parse_origin_form("/a?b?c")->query() == "b?c");
    const auto evil = parse_origin_form("//evil.com/x");
    CHECK(evil.has_value() && evil->path() == "//evil.com/x" && evil->segments().size() == 3);
    CHECK(evil->segments().front().empty() && evil->segments()[1] == "evil.com" && evil->segments().back() == "x");
    CHECK(fails_with(parse_origin_form(""), error::missing_leading_slash));
    CHECK(fails_with(parse_origin_form("a/b"), error::missing_leading_slash));
    CHECK(fails_with(parse_origin_form("*"), error::missing_leading_slash));
    CHECK(fails_with(parse_origin_form("/a#f"), error::fragment_not_allowed));
    CHECK(fails_with(parse_origin_form("/a b"), error::invalid_character));
    CHECK(fails_with(parse_origin_form("//[::1]/"), error::invalid_character));
    CHECK(fails_with(parse_origin_form("/a%zz"), error::invalid_percent_encoding));
    CHECK(fails_with(parse_origin_form("/abc", {.max_input_length = 3}), error::input_too_long));

    CHECK(parse_authority("example.com:443")->host_kind() == host_kind::name);
    CHECK(parse_authority("example.com:443")->port() == "443");
    CHECK(parse_authority("127.0.0.1:8080")->host_kind() == host_kind::ipv4);
    CHECK(parse_authority("[::1]:443")->host() == "[::1]" && parse_authority("[::1]:443")->port() == "443");
    CHECK(parse_authority("localhost")->host() == "localhost" && !parse_authority("localhost")->has_port());
    CHECK(parse_authority("h:")->has_port() && parse_authority("h:")->port().empty());
    CHECK(parse_authority("u@h:1")->userinfo() == "u" && parse_authority("u@h:1")->host() == "h");
    CHECK(parse_authority("a,b")->host() == "a,b");
    CHECK(parse_authority("")->host().empty() && parse_authority("")->host_kind() == host_kind::name);
    for (const std::string_view text : {"h/x", "h?x", "h#x", "a b", "a@b@c"}) {
        CHECK(fails_with(parse_authority(text), error::invalid_character));
    }
    CHECK(fails_with(parse_authority("[::1"), error::invalid_ip_literal));
    CHECK(fails_with(parse_authority("h:8x"), error::invalid_port));
    CHECK(fails_with(parse_authority("h:80:90"), error::invalid_port));
    CHECK(fails_with(parse_authority("h%zz"), error::invalid_percent_encoding));
    CHECK(fails_with(parse_authority("abc", {.max_input_length = 2}), error::input_too_long));

    const auto path = parse_path("a:b/c");
    CHECK(path.has_value() && !path->is_absolute() && path->size() == 2 && path->front() == "a:b");
    CHECK(fails_with(parse_path("a?b"), error::invalid_character));
    CHECK(parse_query("a=1&b")->size() == 2);
    CHECK(parse_query("a+b=1", {.plus_as_space = true})->contains("a b"));
    CHECK(fails_with(parse_query("a#b"), error::invalid_character));
    CHECK(fails_with(parse_query("ab", {}, {.max_input_length = 1}), error::input_too_long));
    return true;
}

static_assert(check_part_entries());

TEST(constexpr_test, part_entries) { EXPECT_TRUE(check_part_entries()); }

constexpr auto check_partial_views() -> bool {
    constexpr std::string_view target = "/a%20b/c?x=1&y";
    const auto origin_form = uripp::parse_origin_form(target);
    CHECK(origin_form.has_value());
    CHECK(origin_form->text() == target && origin_form->text().data() == target.data());
    CHECK(origin_form->segments().front() == "a%20b" && origin_form->params().contains("y"));
    CHECK(origin_form->params().find("x")->value() == "1");
    CHECK(origin_form->target() == target && origin_form->resource() == target);
    CHECK(uripp::origin_form_view{}.path().empty() && !uripp::origin_form_view{}.has_query());
    CHECK(uripp::origin_form_view{}.target().empty() && uripp::origin_form_view{}.segments().empty());

    constexpr std::string_view host = "u:p@[::1]:0443";
    const auto authority = uripp::parse_authority(host);
    CHECK(authority.has_value() && authority->text() == host);
    CHECK(authority->has_userinfo() && authority->has_user() && authority->has_password());
    CHECK(authority->userinfo() == "u:p" && authority->user() == "u" && authority->password() == "p");
    CHECK(authority->host() == "[::1]" && authority->host_kind() == host_kind::ipv6);
    CHECK(authority->host_ipv6() == uripp::ipv6_address::loopback() && authority->host_address() == "::1");
    CHECK(!authority->host_ipv4().has_value() && !authority->host_ipvfuture().has_value());
    CHECK(port_is(authority->port_number(), port{443}));
    CHECK(authority->host_and_port() == "[::1]:0443" && authority->host_and_port().data() == host.data() + 4);
    CHECK(uripp::parse_authority("192.0.2.1")->host_ipv4() == uripp::ipv4_address{std::uint32_t{0xC0000201}});
    const auto future = uripp::parse_authority("[v1.x]");
    CHECK(future.has_value() && future->host_ipvfuture().has_value() && future->host_ipvfuture()->address == "x");
    CHECK(port_is(uripp::parse_authority("h:")->port_number(), port{}));
    CHECK(fails_with(uripp::parse_authority("h:65536")->port_number(), error::port_out_of_range));
    CHECK(uripp::authority_view{}.host().empty() && uripp::authority_view{}.host_kind() == host_kind::name);
    CHECK(!uripp::authority_view{}.has_port() && uripp::authority_view{}.host_and_port().empty());
    return true;
}

static_assert(check_partial_views());

TEST(constexpr_test, partial_views) { EXPECT_TRUE(check_partial_views()); }

// 20 000-byte literals within the default step limits

// Each literal is exactly 20 000 bytes: a head and a tail of 20 bytes together, around 999 copies of a 20-byte unit.
// The macros only repeat a string literal, so that adjacent literals concatenate; parentheses around the argument
// would stop that.
// NOLINTBEGIN(bugprone-macro-parentheses)
#define REPEAT_10(s) s s s s s s s s s s
#define REPEAT_111(s) REPEAT_10(REPEAT_10(s)) REPEAT_10(s) s
#define REPEAT_999(s)                                                                                                  \
    REPEAT_111(s)                                                                                                      \
    REPEAT_111(s) REPEAT_111(s) REPEAT_111(s) REPEAT_111(s) REPEAT_111(s) REPEAT_111(s) REPEAT_111(s) REPEAT_111(s)
// NOLINTEND(bugprone-macro-parentheses)

constexpr uri_view long_path_literal = "http://h/aaaaaaaaaaa" REPEAT_999("seg/seg/seg/seg/seg/") ""_uri;
constexpr uri_view long_encoded_path_literal = "http://h/aaaaaaaaaaa" REPEAT_999("%41%41%41%41%41%41aa") ""_uri;
constexpr uri_view long_relative_path_literal = "aaaaaaaaaaaaaaaaaaaa" REPEAT_999("aaaaaaaaaaaaaaaaaaaa") ""_uri;
constexpr uri_view long_scheme_literal = "aaaaaaaaaaaaaaaaaaa" REPEAT_999("aaaaaaaaaaaaaaaaaaaa") ":"_uri;
constexpr uri_view long_host_literal = "http://aaaaaaaaaaaa" REPEAT_999("aaaaaaaaaaaaaaaaaaaa") "/"_uri;
constexpr uri_view long_userinfo_literal = "http://u:pppppppp" REPEAT_999("pppppppppppppppppppp") "@h/"_uri;
constexpr uri_view long_ipvfuture_literal = "http://[v1.aaaaaaa" REPEAT_999("aaaaaaaaaaaaaaaaaaaa") "]/"_uri;
constexpr uri_view long_port_literal = "http://h:11111111111" REPEAT_999("11111111111111111111") ""_uri;
constexpr uri_view long_query_literal = "http://h/?aaaaaaaaaa" REPEAT_999("a=b&a=b&a=b&a=b&a=b&") ""_uri;
constexpr uri_view long_fragment_literal = "http://h/#ffffffffff" REPEAT_999("ffffffffffffffffffff") ""_uri;

constexpr std::string_view long_origin_form_path_literal = "/aaaaaaaaaaaaaaaaaaa" REPEAT_999("seg/seg/seg/seg/seg/");
constexpr std::string_view long_origin_form_query_literal = "/?aaaaaaaaaaaaaaaaaa" REPEAT_999("a=b&a=b&a=b&a=b&a=b&");
constexpr std::string_view long_part_path_literal = "aaaaaaaaaaaaaaaaaaaa" REPEAT_999("seg/seg/seg/seg/seg/");
constexpr std::string_view long_part_query_literal = "aaaaaaaaaaaaaaaaaaaa" REPEAT_999("a=b&a=b&a=b&a=b&a=b&");
constexpr std::string_view long_authority_host_literal = "aaaaaaaaaaaaaaaaa" REPEAT_999("aaaaaaaaaaaaaaaaaaaa") ":80";
constexpr std::string_view long_authority_userinfo_literal =
    "u:pppppppppppppppp" REPEAT_999("pppppppppppppppppppp") "@h";

#undef REPEAT_999
#undef REPEAT_111
#undef REPEAT_10

constexpr auto check_long_literals() -> bool {
    CHECK(long_path_literal.text().size() == long_length && long_path_literal.path().size() == long_length - 8);
    CHECK(long_encoded_path_literal.text().size() == long_length);
    CHECK(long_encoded_path_literal.path().size() == long_length - 8);
    CHECK(long_relative_path_literal.text().size() == long_length);
    CHECK(long_relative_path_literal.path().size() == long_length);
    CHECK(long_scheme_literal.text().size() == long_length);
    CHECK(long_scheme_literal.scheme().size() == long_length - 1);
    CHECK(long_host_literal.text().size() == long_length && long_host_literal.host().size() == long_length - 8);
    CHECK(long_userinfo_literal.text().size() == long_length);
    CHECK(long_userinfo_literal.userinfo().size() == long_length - 10);
    CHECK(long_ipvfuture_literal.text().size() == long_length);
    CHECK(long_ipvfuture_literal.host_kind() == host_kind::ipvfuture);
    CHECK(long_ipvfuture_literal.host().size() == long_length - 8);
    CHECK(long_port_literal.text().size() == long_length && long_port_literal.port().size() == long_length - 9);
    CHECK(long_query_literal.text().size() == long_length && long_query_literal.query().size() == long_length - 10);
    CHECK(long_fragment_literal.text().size() == long_length);
    CHECK(long_fragment_literal.fragment().size() == long_length - 10);
    return true;
}

static_assert(check_long_literals());

TEST(constexpr_test, long_literals) { EXPECT_TRUE(check_long_literals()); }

/// Whether `text` is 20 000 bytes and parses as an origin-form whose component `c` is `size` bytes long.
constexpr auto origin_form_parses_long(std::string_view text, component c, std::size_t size) -> bool {
    const auto table = uripp::detail::parse_origin_form_table(text);
    CHECK(text.size() == long_length && table.has_value());
    CHECK(table->slice(c, text).size() == size);
    return true;
}

/// Whether `text` is 20 000 bytes and parses as an authority whose component `c` is `size` bytes long.
constexpr auto authority_parses_long(std::string_view text, component c, std::size_t size) -> bool {
    const auto table = uripp::detail::parse_authority_table(text);
    CHECK(text.size() == long_length && table.has_value());
    CHECK(table->slice(c, text).size() == size);
    return true;
}

constexpr auto part_is_valid_long(std::string_view text, component c) -> bool {
    CHECK(text.size() == long_length);
    CHECK((c == component::path ? uripp::detail::check_path(text) : uripp::detail::check_query(text)).has_value());
    return true;
}

// One static_assert per input: the step limit applies to each constant evaluation.
static_assert(origin_form_parses_long(long_origin_form_path_literal, component::path, long_length));
static_assert(origin_form_parses_long(long_origin_form_query_literal, component::query, long_length - 2));
static_assert(part_is_valid_long(long_part_path_literal, component::path));
static_assert(part_is_valid_long(long_part_query_literal, component::query));
static_assert(authority_parses_long(long_authority_host_literal, component::host, long_length - 3));
static_assert(authority_parses_long(long_authority_userinfo_literal, component::userinfo, long_length - 2));

TEST(constexpr_test, long_part_literals) {
    EXPECT_TRUE(origin_form_parses_long(long_origin_form_path_literal, component::path, long_length));
    EXPECT_TRUE(origin_form_parses_long(long_origin_form_query_literal, component::query, long_length - 2));
    EXPECT_TRUE(part_is_valid_long(long_part_path_literal, component::path));
    EXPECT_TRUE(part_is_valid_long(long_part_query_literal, component::query));
    EXPECT_TRUE(authority_parses_long(long_authority_host_literal, component::host, long_length - 3));
    EXPECT_TRUE(authority_parses_long(long_authority_userinfo_literal, component::userinfo, long_length - 2));
}

} // namespace
