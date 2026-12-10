#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "http://[fe80::1]/"_uri;
static_assert(!uri.text().empty());
