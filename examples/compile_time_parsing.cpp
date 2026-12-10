// Compile-time parsing: a URI literal is parsed by the compiler, and an invalid one does not compile; parsing and
// reading also work in any constant expression.

#include "uripp.hpp"

#include <format>
#include <iostream>

using namespace uripp::literals;

// The literal refers to its own characters, which live as long as the program.
constexpr uripp::uri_view api = "https://api.example.com:8443/v1/users?limit=10"_uri;

static_assert(api.host() == "api.example.com");
static_assert(api.host_kind() == uripp::host_kind::name);
static_assert(api.port() == "8443");
static_assert(api.segments().size() == 2 && api.segments()[1] == "users");
static_assert(api.params().find("limit")->value() == "10");

// Relative references are literals too, and any grammar works with uripp::parse in a constant expression.
constexpr uripp::uri_view users = "/v1/users"_uri;
static_assert(users.reference_kind() == uripp::reference_kind::absolute_path);
constexpr auto checked = uripp::parse("mailto:a@example.org", uripp::grammar::absolute_uri);
static_assert(checked.has_value() && checked->path() == "a@example.org");

// An invalid literal is a compile error that names the error; Clang also shows its value, 3 for invalid_character:
//     constexpr auto bad = "https://api example.com/"_uri;
// error: ... non-constexpr function 'uri_literal_invalid_character' ... in call to 'uri_literal_failed(3)'

auto main() -> int { // NOLINT(bugprone-exception-escape): an exception from std::format or std::cout ends the program
    std::cout << std::format("{} has the host {} and the path {}\n", api, api.host(), api.path());
    std::cout << std::format("{} is an absolute-path reference\n", users);
    return 0;
}
