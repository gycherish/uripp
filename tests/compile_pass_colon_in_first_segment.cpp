// Must compile: the twin of compile_fail_colon_in_first_segment.cpp, with a valid URI literal.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "./1a:b"_uri;
static_assert(!uri.text().empty());
