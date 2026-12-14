// A space in the host.

#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://a b/"_uri;
static_assert(!uri.text().empty());
