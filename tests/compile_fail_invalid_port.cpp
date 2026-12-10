// Must not compile (CONST-2): the URI literal has a letter in its port, an invalid port. Its twin
// compile_pass_invalid_port.cpp differs only in the literal, and must compile.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h:8o/"_uri;
static_assert(!uri.text().empty());
