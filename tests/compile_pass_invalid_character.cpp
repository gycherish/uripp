// Must compile: the twin of compile_fail_invalid_character.cpp, with a valid URI literal.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://a%20b/"_uri;
static_assert(!uri.text().empty());
