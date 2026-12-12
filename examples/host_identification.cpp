// Host identification: the kind of the host, decided by RFC 3986 whatever the scheme; the numbers of IP addresses
// and the RFC 5952 text of IPv6; the parts of an IPvFuture; the decoded host name, checked for delimiters; and an IP
// address text parsed alone, with the checks for loopback and other special addresses.

#include "uripp.hpp"

#include <format>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    for (const std::string_view text : {"http://192.0.2.1:8080/", "http://[2001:DB8:0:0::1]/",
             "http://[v1.fe80::a+en1]/", "http://0x7f.1/", "http://ex%61mple.com/", "mailto:a@example.org"}) {
        const auto uri = uripp::parse(text);
        if (!uri) {
            std::cout << std::format("unexpected error: {}\n", make_error_code(uri.error()).message());
            return 1;
        }
        std::cout << text << '\n';
        switch (uri->host_kind()) {
        case uripp::host_kind::ipv4:
            if (const auto address = uri->host_ipv4()) {
                std::cout << std::format("  IPv4 {} = 0x{:08X}\n", address->to_string(), address->to_uint());
            }
            break;
        case uripp::host_kind::ipv6:
            if (const auto address = uri->host_ipv6()) {
                std::cout << std::format("  IPv6 {}, RFC 5952 text {}\n", uri->host_address(), address->to_string());
            }
            break;
        case uripp::host_kind::ipvfuture:
            if (const auto future = uri->host_ipvfuture()) {
                std::cout << std::format("  IPvFuture version {}, address {}\n", future->version, future->address);
            }
            break;
        case uripp::host_kind::name: {
            // "0x7f.1" is a host name: only four decimal numbers make an IPv4 address.
            const uripp::result<std::string> decoded = uri->decoded_host();
            if (!decoded) {
                std::cout << std::format("unexpected error: {}\n", make_error_code(decoded.error()).message());
                return 1;
            }
            std::cout << std::format("  host name {}, decoded {}\n", uri->host(), *decoded);
            break;
        }
        case uripp::host_kind::none:
            std::cout << "  no authority, no host\n";
            break;
        }
    }

    // A host name whose decoded form holds a delimiter or a control byte is an error, so it cannot pass as another
    // host; its original form stays readable.
    const auto tricky = uripp::parse("http://good.example%2Fevil.example/");
    if (!tricky) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(tricky.error()).message());
        return 1;
    }
    const uripp::result<std::string> decoded = tricky->decoded_host();
    if (!decoded) {
        std::cout << std::format("{}: {}; the host is still \"{}\"\n", tricky->text(),
            make_error_code(decoded.error()).message(), tricky->host());
    }

    // An empty host exists: has_host() is true and host() is empty.
    const auto empty = uripp::parse("qemu:///system");
    if (!empty) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(empty.error()).message());
        return 1;
    }
    std::cout << std::format("{}: has a host {}, empty {}\n", empty->text(), empty->has_host(), empty->host().empty());

    // An address text alone, without brackets, follows the same rules as a host: "0177.0.0.1" is no IPv4 address.
    const uripp::result<uripp::ipv4_address> ipv4 = uripp::parse_ipv4_address("127.0.0.53");
    if (!ipv4) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(ipv4.error()).message());
        return 1;
    }
    const uripp::ipv6_address mapped{*ipv4};
    std::cout << std::format(
        "{}: loopback {}, IPv4-mapped {}\n", ipv4->to_string(), ipv4->is_loopback(), mapped.to_string());
    const uripp::result<uripp::ipv6_address> ipv6 = uripp::parse_ipv6_address("0:0:0:0:0:0:0:1");
    if (!ipv6) {
        std::cout << std::format("unexpected error: {}\n", make_error_code(ipv6.error()).message());
        return 1;
    }
    std::cout << std::format("{}: loopback {}, equal to loopback() {}\n", ipv6->to_string(), ipv6->is_loopback(),
        *ipv6 == uripp::ipv6_address::loopback());
    const uripp::result<uripp::ipv4_address> octal = uripp::parse_ipv4_address("0177.0.0.1");
    if (octal) {
        std::cout << "unexpected success\n";
        return 1;
    }
    std::cout << std::format("0177.0.0.1: {}\n", make_error_code(octal.error()).message());
    return 0;
}
