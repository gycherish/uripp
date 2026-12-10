// Must not compile (CONST-2): the URI literal has a '%' without two hexadecimal digits after it. Its twin
// compile_pass_invalid_percent_encoding.cpp differs only in the literal, and must compile.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h/a%2"_uri;
static_assert(!uri.text().empty());
