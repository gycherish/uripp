#include "uripp/parse.hpp"

using namespace uripp::literals;

constexpr uripp::uri_view uri = "./1a:b"_uri;
static_assert(!uri.text().empty());
