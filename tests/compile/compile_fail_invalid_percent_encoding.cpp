// A '%' followed by one hexadecimal digit only.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h/a%2"_uri;
static_assert(!uri.text().empty());
