#pragma once

#include "uripp/resolve.hpp"

#include <concepts>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

namespace uripp {

template <class Base, class Ref>
requires std::derived_from<Base, uri_base> && std::derived_from<Ref, uri_base>
auto resolve(const Base& base, const Ref& ref) -> result<uri> {
    if (!base.has_scheme()) {
        return std::unexpected{error::base_not_uri};
    }
    const detail::uri_parts from_base = detail::parts_of(base);
    const detail::uri_parts from_ref = detail::parts_of(ref);
    // The path the pieces of `parts` refer to when it is computed: it must outlive the assembly.
    std::string path;
    // A path without dot segments is what removing them would give.
    const auto without_dot_segments = [&path](std::string_view p) -> detail::piece_list {
        if (!detail::has_dot_segments(p)) {
            return {detail::piece{p}};
        }
        path = detail::remove_dot_segments(p);
        return {detail::piece{std::string_view{path}}};
    };
    detail::uri_parts parts;
    if (ref.has_scheme() || ref.has_authority()) {
        parts = from_ref;
        if (!ref.has_scheme()) {
            parts.scheme = from_base.scheme;
        }
        parts.path = without_dot_segments(ref.path());
    } else {
        parts = from_base;
        if (ref.path().empty()) {
            // RFC 3986 takes the path of the base as it is here, dot segments and all.
            if (ref.has_query()) {
                parts.query = from_ref.query;
            }
        } else {
            if (ref.path().starts_with('/')) {
                parts.path = without_dot_segments(ref.path());
            } else {
                path = detail::merge_paths(base.has_authority(), base.path(), ref.path());
                parts.path = without_dot_segments(path);
            }
            parts.query = from_ref.query;
        }
    }
    parts.fragment = from_ref.fragment;
    result<detail::assembled> assembled = detail::assemble(parts);
    if (!assembled) {
        return std::unexpected{assembled.error()};
    }
    return detail::access::construct<uri>(std::move(assembled->text), assembled->offsets);
}

} // namespace uripp
