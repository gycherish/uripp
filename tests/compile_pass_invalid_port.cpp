// Must compile: the twin of compile_fail_invalid_port.cpp, with a valid URI literal.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h:80/"_uri;
static_assert(!uri.text().empty());
