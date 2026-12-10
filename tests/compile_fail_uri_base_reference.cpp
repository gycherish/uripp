// Through a uri_base reference an accessor has no text to read: a static_assert in uri_base says so.

#include "uripp/parse.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <string_view>

using namespace uripp::literals;

constexpr auto host_of(const uripp::uri_base& uri) -> std::string_view { return uri.host(); }

static_assert(host_of("http://h/"_uri) == "h");
