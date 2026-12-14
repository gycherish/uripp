// A letter in the port.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://h:8o/"_uri;
static_assert(!uri.text().empty());
