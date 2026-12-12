#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/detail/layout.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/error.hpp"
#include "uripp/uri.hpp"
#include "uripp/uri_base.hpp"

#include <concepts>

namespace uripp {

/// Resolves `ref` against `base` by the strict algorithm of RFC 3986 section 5.2, into a new value: a reference with
/// a scheme is taken as it is, even when the base has the same scheme. Nothing is normalized but the removal of dot
/// segments, so "%2E" is no dot, and the case and the percent-encoding of every component stay as they are. An
/// authority of the reference is taken whole, userinfo included, and the fragment of the base is ignored. A path
/// that would read as an authority gets "/." before it: "..//c" against "foo:/a/b" gives "foo:/.//c".
///
/// Fails with base_not_uri when `base` has no scheme, and with result_too_long when the result is longer than
/// max_length. The result refers to neither argument.
template <class Base, class Ref>
requires std::derived_from<Base, uri_base> && std::derived_from<Ref, uri_base>
[[nodiscard]] auto resolve(const Base& base, const Ref& ref) -> result<uri>;

} // namespace uripp

#include "uripp/impl/resolve.ipp"
