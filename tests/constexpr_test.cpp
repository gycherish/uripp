// Each group of checks is a constexpr function that runs twice: in a static_assert, in constant evaluation, and in a
// test, at run time. A failing check calls a function that is not constexpr, so the compiler stops at that check.

#include "uripp.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/ascii.hpp"
#include "uripp/detail/ip_parse.hpp"
#include "uripp/detail/offset_table.hpp"
#include "uripp/detail/parser.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"

#include <gtest/gtest.h>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

namespace {

using uripp::charset;
using uripp::error;

/// Reports a failed check at run time; in constant evaluation, calling it is the error.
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

// error-reporting

constexpr auto check_error_reporting() -> bool {
    CHECK(uripp::max_length == 2'147'483'647);
    CHECK(static_cast<int>(error::input_too_long) == 1 && static_cast<int>(error::base_not_uri) == 14);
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

// percent-encoding: charsets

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

// percent-encoding: validation and decoding without allocation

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
    return true;
}

static_assert(check_validation());

TEST(constexpr_test, validation_and_decoding) { EXPECT_TRUE(check_validation()); }

// percent-encoding: ASCII and hexadecimal tools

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
    return true;
}

static_assert(check_ascii_and_hex());

TEST(constexpr_test, ascii_and_hex) { EXPECT_TRUE(check_ascii_and_hex()); }

// ip-address-conversion: address types

constexpr auto check_address_types() -> bool {
    using uripp::ipv4_address;
    using uripp::ipv6_address;
    constexpr ipv4_address loopback{std::uint32_t{0x7F000001}};
    CHECK(loopback.bytes() == std::array<std::uint8_t, 4>{127, 0, 0, 1});
    CHECK(loopback.to_uint() == 0x7F000001U);
    CHECK(loopback == ipv4_address{std::array<std::uint8_t, 4>{127, 0, 0, 1}});
    CHECK((ipv4_address{} <=> loopback) == std::strong_ordering::less);
    CHECK(ipv4_address{}.to_uint() == 0);

    std::array<std::uint8_t, 16> one{};
    one[15] = 1;
    CHECK(ipv6_address{one}.bytes() == one);
    CHECK(ipv6_address{} < ipv6_address{one});
    CHECK(ipv6_address{one} == ipv6_address{one});
    return true;
}

static_assert(check_address_types());

TEST(constexpr_test, address_types) { EXPECT_TRUE(check_address_types()); }

// ip-address-conversion: parsing

constexpr auto check_ip_parsing() -> bool {
    using namespace uripp::detail;
    CHECK(parse_ipv4("192.0.2.1") == uripp::ipv4_address{std::uint32_t{0xC0000201}});
    CHECK(!parse_ipv4("1.2.3.04").has_value());
    CHECK(!parse_ipv4("0x7f.1").has_value());

    std::array<std::uint8_t, 16> mapped{};
    mapped[10] = 0xFF;
    mapped[11] = 0xFF;
    mapped[12] = 192;
    mapped[15] = 1;
    CHECK(parse_ipv6("::ffff:192.0.0.1") == uripp::ipv6_address{mapped});
    CHECK(parse_ipv6("::") == uripp::ipv6_address{});
    CHECK(parse_ipv6("1:2:3:4:5:6:7:8").has_value());
    CHECK(fails_with(parse_ipv6("1::2::3"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("::1.2.3.256"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("1:2"), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipv6("fe80::1%25eth0"), error::invalid_ip_literal));

    const auto future = parse_ipvfuture("vF.a:b");
    CHECK(future.has_value() && future->version == "F" && future->address == "a:b");
    CHECK(fails_with(parse_ipvfuture("v1."), error::invalid_ip_literal));
    CHECK(fails_with(parse_ipvfuture("x1.a"), error::invalid_ip_literal));
    return true;
}

static_assert(check_ip_parsing());

TEST(constexpr_test, ip_parsing) { EXPECT_TRUE(check_ip_parsing()); }

// syntax-parsing: parsing and the offset table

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

// syntax-parsing: component validation and the legality prefix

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

// syntax-parsing: segments and parameters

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

// syntax-parsing: 20 000-byte input within the default step limits (CONST-4)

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

// uri-reading: parsing into a view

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

// uri-reading: components, reference kinds, equality and order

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

// uri-reading: ports and the built-in scheme table

using port = std::optional<std::uint16_t>;

/// Whether a port result holds the number, or the lack of one, `expected`.
constexpr auto port_is(const uripp::result<port>& r, port expected) -> bool { return r.has_value() && *r == expected; }

/// Whether the scheme is built in with this empty_path_as_slash.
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

// uri-reading: hosts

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

// uri-reading: segments and parameters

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

// uri-reading: URI literals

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

// uri-reading: 20 000-byte URI literals within the default step limits (CONST-4)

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

} // namespace
