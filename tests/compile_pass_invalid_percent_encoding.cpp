// Must compile: the twin of compile_fail_invalid_percent_encoding.cpp, with a valid URI literal.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h/a%2F"_uri;
static_assert(!uri.text().empty());
