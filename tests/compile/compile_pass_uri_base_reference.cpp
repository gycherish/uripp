#include "uripp/parse.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <string_view>

using namespace uripp::literals;

constexpr auto host_of(const uripp::uri_view& uri) -> std::string_view { return uri.host(); }

static_assert(host_of("http://h/"_uri) == "h");
