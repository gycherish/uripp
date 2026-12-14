#pragma once

#include "uripp/ip_address.hpp"
#include "uripp/parse.hpp"
#include "uripp/scheme.hpp"
#include "uripp/types.hpp"
#include "uripp/uri_view.hpp"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Reference implementations written from RFC 3986 rather than from the library, for tests and fuzz targets to compare
// the library with. They use no test framework, so that a fuzz target can include them.

namespace uripp_test {

inline constexpr std::string_view alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
inline constexpr std::string_view digit = "0123456789";
inline constexpr std::string_view sub_delims = "!$&'()*+,;=";

inline auto unreserved() -> std::string { return std::string{alpha} + std::string{digit} + "-._~"; }

/// "%XX" of a byte, written from RFC 3986 section 2.1, with hexadecimal digits of either case.
inline auto percent_encoded(char c, bool upper) -> std::string {
    const std::string_view digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    const auto b = static_cast<unsigned char>(c);
    return std::string{'%', digits[b / 16], digits[b % 16]};
}

/// The five components of RFC 3986 section 5.2.1 as their original text; only the path always exists.
struct rfc_components {
    std::optional<std::string> scheme;
    std::optional<std::string> authority;
    std::string path;
    std::optional<std::string> query;
    std::optional<std::string> fragment;
};

/// The original text of a component that exists; nothing for one that does not.
inline auto text_if_exists(bool exists, std::string_view original) -> std::optional<std::string> {
    return exists ? std::optional<std::string>{original} : std::nullopt;
}

/// The components of `text`, which must parse; those of the empty reference when it does not.
inline auto rfc_components_of(std::string_view text) -> rfc_components {
    const uripp::uri_view u = uripp::parse(text).value_or(uripp::uri_view{});
    return {.scheme = text_if_exists(u.has_scheme(), u.scheme()),
        .authority = text_if_exists(u.has_authority(), u.authority()),
        .path = std::string{u.path()},
        .query = text_if_exists(u.has_query(), u.query()),
        .fragment = text_if_exists(u.has_fragment(), u.fragment())};
}

/// RFC 3986 section 5.2.4, step by step on an input and an output buffer as the RFC states it, without the library.
inline auto rfc_remove_dot_segments(std::string input) -> std::string {
    std::string output;
    const auto remove_last_segment = [&output]() -> void {
        const std::size_t slash = output.rfind('/');
        output.erase(slash == std::string::npos ? 0 : slash);
    };
    while (!input.empty()) {
        if (input.starts_with("../")) {
            input.erase(0, 3);
        } else if (input.starts_with("./")) {
            input.erase(0, 2);
        } else if (input.starts_with("/./")) {
            input.replace(0, 3, "/");
        } else if (input == "/.") {
            input = "/";
        } else if (input.starts_with("/../")) {
            input.replace(0, 4, "/");
            remove_last_segment();
        } else if (input == "/..") {
            input = "/";
            remove_last_segment();
        } else if (input == "." || input == "..") {
            input.clear();
        } else {
            const std::size_t end = input.find('/', 1);
            const std::size_t length = end == std::string::npos ? input.size() : end;
            output += input.substr(0, length);
            input.erase(0, length);
        }
    }
    return output;
}

/// RFC 3986 section 5.2.3.
inline auto rfc_merge(const rfc_components& base, const std::string& ref_path) -> std::string {
    if (base.authority && base.path.empty()) {
        return "/" + ref_path;
    }
    const std::size_t slash = base.path.rfind('/');
    return slash == std::string::npos ? ref_path : base.path.substr(0, slash + 1) + ref_path;
}

/// The prefix that the legality rules of the library put before `path`, written from the rules themselves.
inline auto rfc_legality_prefix(bool has_scheme, bool has_authority, std::string_view path) -> std::string_view {
    const std::string_view first_segment = path.substr(0, path.find('/'));
    if (has_authority && !path.empty() && !path.starts_with('/')) {
        return "/";
    }
    if (!has_authority && path.starts_with("//")) {
        return "/.";
    }
    if (!has_scheme && !has_authority && !path.starts_with('/') && first_segment.contains(':')) {
        return "./";
    }
    return "";
}

/// `ref` resolved against `base`, which must have a scheme, line by line as the pseudocode of RFC 3986 sections 5.2.2
/// and 5.3 states it; then the path gets the prefix that the legality rules of the library require.
inline auto resolve_by_rfc(std::string_view base, std::string_view ref) -> std::string {
    const rfc_components b = rfc_components_of(base);
    const rfc_components r = rfc_components_of(ref);
    rfc_components t;
    if (r.scheme) {
        t.scheme = r.scheme;
        t.authority = r.authority;
        t.path = rfc_remove_dot_segments(r.path);
        t.query = r.query;
    } else {
        if (r.authority) {
            t.authority = r.authority;
            t.path = rfc_remove_dot_segments(r.path);
            t.query = r.query;
        } else {
            if (r.path.empty()) {
                t.path = b.path;
                t.query = r.query ? r.query : b.query;
            } else {
                if (r.path.starts_with('/')) {
                    t.path = rfc_remove_dot_segments(r.path);
                } else {
                    t.path = rfc_merge(b, r.path);
                    t.path = rfc_remove_dot_segments(t.path);
                }
                t.query = r.query;
            }
            t.authority = b.authority;
        }
        t.scheme = b.scheme;
    }
    t.fragment = r.fragment;

    std::string result;
    if (t.scheme) {
        result += *t.scheme + ":";
    }
    if (t.authority) {
        result += "//" + *t.authority;
    }
    result += rfc_legality_prefix(t.scheme.has_value(), t.authority.has_value(), t.path);
    result += t.path;
    if (t.query) {
        result += "?" + *t.query;
    }
    if (t.fragment) {
        result += "#" + *t.fragment;
    }
    return result;
}

// A recognizer written straight from the ABNF of RFC 3986 appendix A. A pattern runs from every start position at
// once: given the positions where a match may start, it gives every position where one can end.
namespace rfc_abnf {

inline constexpr std::size_t max_length = 127;

using positions = std::bitset<max_length + 1>;

struct pattern {
    enum class kind : std::uint8_t { literal, one_of, sequence, either, repeat };
    kind type{};
    /// The text of a literal, or the bytes of a one_of.
    std::string text{};
    /// The parts of a sequence or an either; the single repeated part of a repeat.
    std::vector<pattern> parts{};
    std::size_t min{};
    std::size_t max{};
};

inline auto literal(std::string_view text) -> pattern {
    return {.type = pattern::kind::literal, .text = std::string{text}};
}

inline auto one_of(std::string_view chars) -> pattern {
    return {.type = pattern::kind::one_of, .text = std::string{chars}};
}

inline auto sequence(std::vector<pattern> parts) -> pattern {
    return {.type = pattern::kind::sequence, .parts = std::move(parts)};
}

inline auto either(std::vector<pattern> options) -> pattern {
    return {.type = pattern::kind::either, .parts = std::move(options)};
}

inline auto repeat(const pattern& p, std::size_t min, std::size_t max) -> pattern {
    return {.type = pattern::kind::repeat, .parts = {p}, .min = min, .max = max};
}

inline auto run(const pattern& p, std::string_view s, const positions& starts) -> positions {
    positions ends;
    switch (p.type) {
    case pattern::kind::literal:
    case pattern::kind::one_of:
        for (std::size_t at = 0; at <= s.size(); ++at) {
            if (!starts[at]) {
                continue;
            }
            const std::string_view rest = s.substr(at);
            if (p.type == pattern::kind::one_of) {
                if (!rest.empty() && p.text.find(rest.front()) != std::string::npos) {
                    ends.set(at + 1);
                }
            } else if (rest.starts_with(p.text)) {
                ends.set(at + p.text.size());
            }
        }
        break;
    case pattern::kind::sequence:
        ends = starts;
        for (const pattern& part : p.parts) {
            ends = run(part, s, ends);
        }
        break;
    case pattern::kind::either:
        for (const pattern& option : p.parts) {
            ends |= run(option, s, starts);
        }
        break;
    case pattern::kind::repeat: {
        if (p.min == 0) {
            ends = starts;
        }
        positions current = starts;
        for (std::size_t count = 1; count <= p.max && current.any(); ++count) {
            current = run(p.parts.front(), s, current);
            if (count >= p.min) {
                ends |= current;
            }
        }
        break;
    }
    }
    return ends;
}

struct grammar {
    pattern ipv4;
    pattern ipv6;
};

inline auto make_grammar() -> grammar {
    const pattern decimal = one_of(digit);
    const pattern hexdig = one_of("0123456789ABCDEFabcdef");
    const pattern dec_octet = either({
        decimal,
        sequence({one_of("123456789"), decimal}),
        sequence({literal("1"), decimal, decimal}),
        sequence({literal("2"), one_of("01234"), decimal}),
        sequence({literal("25"), one_of("012345")}),
    });
    pattern ipv4 = sequence({dec_octet, literal("."), dec_octet, literal("."), dec_octet, literal("."), dec_octet});
    const pattern h16 = repeat(hexdig, 1, 4);
    const pattern h16_colon = sequence({h16, literal(":")});
    const pattern ls32 = either({sequence({h16, literal(":"), h16}), ipv4});
    const auto before_gap = [&](std::size_t most) -> pattern {
        return repeat(sequence({repeat(h16_colon, 0, most), h16}), 0, 1);
    };
    pattern ipv6 = either({
        sequence({repeat(h16_colon, 6, 6), ls32}),
        sequence({literal("::"), repeat(h16_colon, 5, 5), ls32}),
        sequence({repeat(h16, 0, 1), literal("::"), repeat(h16_colon, 4, 4), ls32}),
        sequence({before_gap(1), literal("::"), repeat(h16_colon, 3, 3), ls32}),
        sequence({before_gap(2), literal("::"), repeat(h16_colon, 2, 2), ls32}),
        sequence({before_gap(3), literal("::"), h16_colon, ls32}),
        sequence({before_gap(4), literal("::"), ls32}),
        sequence({before_gap(5), literal("::"), h16}),
        sequence({before_gap(6), literal("::")}),
    });
    return {.ipv4 = std::move(ipv4), .ipv6 = std::move(ipv6)};
}

inline auto ip_grammar() -> const grammar& {
    static const grammar instance = make_grammar();
    return instance;
}

/// The longest IPv6address has 45 bytes and the longest IPv4address 15, so a text longer than max_length matches
/// neither, and is not run.
inline auto matches(const pattern& p, std::string_view text) -> bool {
    return text.size() <= max_length && run(p, text, positions{1})[text.size()];
}

} // namespace rfc_abnf

inline auto rfc_is_ipv4_address(std::string_view text) -> bool {
    return rfc_abnf::matches(rfc_abnf::ip_grammar().ipv4, text);
}

inline auto rfc_is_ipv6_address(std::string_view text) -> bool {
    return rfc_abnf::matches(rfc_abnf::ip_grammar().ipv6, text);
}

/// Whether `text` has a "%XX" at `i`, written from RFC 3986 section 2.1.
inline auto rfc_percent_at(std::string_view text, std::size_t i) -> bool {
    const auto hex = [](char c) -> bool { return std::string_view{"0123456789ABCDEFabcdef"}.contains(c); };
    return text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) && hex(text[i + 2]);
}

/// RFC 3986 section 6.2.2.2: each "%XX" of an unreserved byte decoded.
inline auto rfc_decode_unreserved(std::string_view text) -> std::string {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (rfc_percent_at(text, i)) {
            const auto c = static_cast<char>(std::stoi(std::string{text.substr(i + 1, 2)}, nullptr, 16));
            if (unreserved().contains(c)) {
                out.push_back(c);
                i += 2;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

/// RFC 3986 section 6.2.2.1: the hexadecimal digits of each "%XX" in uppercase; or, with `lowercase_others`, every
/// other letter in lowercase instead.
inline auto rfc_change_case(std::string_view text, bool lowercase_others) -> std::string {
    const auto upper = [](char c) -> char { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; };
    const auto lower = [](char c) -> char { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (rfc_percent_at(text, i)) {
            out.push_back('%');
            out.push_back(lowercase_others ? text[i + 1] : upper(text[i + 1]));
            out.push_back(lowercase_others ? text[i + 2] : upper(text[i + 2]));
            i += 2;
        } else {
            out.push_back(lowercase_others ? lower(text[i]) : text[i]);
        }
    }
    return out;
}

/// `text` normalized step by step in the order of RFC 3986 sections 6.2.2 and 6.2.3 as the library states its steps,
/// without the normalization code of the library: the components come from parsing `text`, which must parse, the
/// default ports and the empty paths from the built-in scheme table, and the path gets the prefix of the legality
/// rules.
inline auto normalize_by_rfc(std::string_view text, const uripp::normalize_steps& steps) -> std::string {
    const uripp::uri_view u = uripp::parse(text).value_or(uripp::uri_view{});
    std::optional<std::string> scheme = text_if_exists(u.has_scheme(), u.scheme());
    std::optional<std::string> user = text_if_exists(u.has_userinfo(), u.user());
    std::optional<std::string> password = text_if_exists(u.has_password(), u.password());
    std::string host{u.host()};
    std::optional<std::string> port = text_if_exists(u.has_port(), u.port());
    std::string path{u.path()};
    std::optional<std::string> query = text_if_exists(u.has_query(), u.query());
    std::optional<std::string> fragment = text_if_exists(u.has_fragment(), u.fragment());

    if (steps.lowercase_scheme && scheme) {
        *scheme = rfc_change_case(*scheme, true);
    }
    const auto each_encoded = [&](const auto& change) -> void {
        for (std::optional<std::string>* c : {&user, &password, &query, &fragment}) {
            if (*c) {
                **c = change(**c);
            }
        }
        host = change(host);
        path = change(path);
    };
    if (steps.decode_unreserved) {
        each_encoded([](const std::string& s) -> std::string { return rfc_decode_unreserved(s); });
    }
    if (steps.uppercase_percent_encoding) {
        each_encoded([](const std::string& s) -> std::string { return rfc_change_case(s, false); });
    }
    if (steps.lowercase_host) {
        host = rfc_change_case(host, true);
    }
    if (steps.canonical_ipv6 && u.host_kind() == uripp::host_kind::ipv6) {
        host = "[" + u.host_ipv6().value_or(uripp::ipv6_address{}).to_string() + "]";
    }
    if (steps.remove_dot_segments && path.starts_with('/')) {
        path = rfc_remove_dot_segments(path);
    }
    const std::optional<uripp::scheme_info> entry = scheme ? uripp::builtin_scheme(*scheme) : std::nullopt;
    if (steps.empty_path_as_slash && u.has_authority() && path.empty() && entry && entry->empty_path_as_slash) {
        path = "/";
    }
    if (steps.remove_empty_port && port && port->empty()) {
        port.reset();
    }
    if (steps.remove_default_port && port && !port->empty() && entry && entry->default_port) {
        const std::size_t first = port->find_first_not_of('0');
        const std::string digits = first == std::string::npos ? "0" : port->substr(first);
        if (digits == std::to_string(*entry->default_port)) {
            port.reset();
        }
    }

    std::string result;
    if (scheme) {
        result += *scheme + ":";
    }
    if (u.has_authority()) {
        result += "//";
        if (user) {
            result += *user + (password ? ":" + *password : "") + "@";
        }
        result += host;
        if (port) {
            result += ":" + *port;
        }
    }
    result += rfc_legality_prefix(scheme.has_value(), u.has_authority(), path);
    result += path;
    if (query) {
        result += "?" + *query;
    }
    if (fragment) {
        result += "#" + *fragment;
    }
    return result;
}

} // namespace uripp_test
