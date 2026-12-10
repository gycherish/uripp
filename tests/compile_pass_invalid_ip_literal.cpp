// Must compile: the twin of compile_fail_invalid_ip_literal.cpp, with a valid URI literal.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://[fe80::1]/"_uri;
static_assert(!uri.text().empty());
