// Must not compile (CONST-2): the URI literal has a ':' in the first segment of a relative path. Its twin
// compile_pass_colon_in_first_segment.cpp differs only in the literal, and must compile.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "1a:b"_uri;
static_assert(!uri.text().empty());
