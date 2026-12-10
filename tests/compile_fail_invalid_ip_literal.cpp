// Must not compile (CONST-2): the URI literal has a zone ID in its IPv6 literal, an invalid IP literal. Its twin
// compile_pass_invalid_ip_literal.cpp differs only in the literal, and must compile.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://[fe80::1%25eth0]/"_uri;
static_assert(!uri.text().empty());
