// Must not compile (CONST-2): the URI literal has a space in its host, an invalid character. Its twin
// compile_pass_invalid_character.cpp differs only in the literal, and must compile.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://a b/"_uri;
static_assert(!uri.text().empty());
