#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

/// The text to put before a path so that the assembled URI reference parses back into the same components:
/// "/" when there is an authority and the path is neither empty nor starts with '/'; "/." when there is no authority
/// and the path starts with "//"; "./" when there is neither a scheme nor an authority, the path does not start with
/// '/', and its first segment contains ':'; otherwise the empty string. The three cases exclude one another.
constexpr auto legality_prefix(bool has_scheme, bool has_authority, std::string_view path) noexcept
    -> std::string_view {
    if (has_authority) {
        return !path.empty() && path[0] != '/' ? "/" : "";
    }
    if (path.starts_with("//")) {
        return "/.";
    }
    if (!has_scheme && !path.starts_with('/')) {
        // Up to the first '/', or the whole path when there is none.
        const std::string_view first_segment = path.substr(0, path.find('/'));
        if (first_segment.find(':') != std::string_view::npos) {
            return "./";
        }
    }
    return "";
}

/// Merges the path of a relative reference with the path of its base (RFC 3986 section 5.2.3): "/" and `ref_path`
/// when the base has an authority and an empty path; otherwise the base path up to and including its last '/', then
/// `ref_path`. It allocates once.
inline auto merge_paths(bool base_has_authority, std::string_view base_path, std::string_view ref_path) -> std::string {
    std::string_view head;
    if (base_has_authority && base_path.empty()) {
        head = "/";
    } else {
        const std::size_t slash = base_path.rfind('/');
        head = slash == std::string_view::npos ? std::string_view{} : base_path.substr(0, slash + 1);
    }
    // Each size is at most PTRDIFF_MAX, the size of the largest object, so the sum cannot overflow.
    std::string out;
    out.reserve(head.size() + ref_path.size());
    out.append(head);
    out.append(ref_path);
    return out;
}

/// Removes the dot segments of a path; the result is byte for byte that of RFC 3986 section 5.2.4. Nothing is
/// decoded, so "%2E" is no dot. Each input byte is appended to the output at most once and removed at most once,
/// so the time is linear; the output is never longer than the input, so it allocates once.
inline auto remove_dot_segments(std::string_view path) -> std::string {
    std::string out;
    out.reserve(path.size());
    // Removes the last segment of the output and the '/' before it, if any.
    const auto remove_last_segment = [&out]() -> void {
        const std::size_t slash = out.rfind('/');
        out.resize(slash == std::string::npos ? 0 : slash);
    };
    std::size_t i = 0;
    while (i < path.size()) {
        const std::string_view in{path.data() + i, path.size() - i};
        if (in.starts_with("../")) {
            i += 3;
        } else if (in.starts_with("./") || in.starts_with("/./")) {
            // "./" goes; "/./" becomes the "/" it ends with.
            i += 2;
        } else if (in == "/.") {
            out.push_back('/');
            break;
        } else if (in.starts_with("/../")) {
            remove_last_segment();
            i += 3;
        } else if (in == "/..") {
            remove_last_segment();
            out.push_back('/');
            break;
        } else if (in == "." || in == "..") {
            break;
        } else {
            // The first segment, with the '/' before it if any.
            const std::size_t slash = path.find('/', in[0] == '/' ? i + 1 : i);
            const std::size_t segment_end = slash == std::string_view::npos ? path.size() : slash;
            out.append(path.data() + i, segment_end - i);
            i = segment_end;
        }
    }
    return out;
}

} // namespace uripp::detail
