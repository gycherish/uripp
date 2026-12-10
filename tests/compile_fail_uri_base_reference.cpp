// Must not compile: an accessor called through a uri_base reference has no text to read, and the static_assert in
// uri_base says to call it through uri_view. Its twin compile_pass_uri_base_reference.cpp differs only in the type of
// the parameter, and must compile.

#include "uripp/parse.hpp"
#include "uripp/uri_base.hpp"
#include "uripp/uri_view.hpp"

#include <string_view>

using namespace uripp::literals;

constexpr auto host_of(const uripp::uri_base& uri) -> std::string_view { return uri.host(); }

static_assert(host_of("http://h/"_uri) == "h");
