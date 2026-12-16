#pragma once

#include "uripp/detail/path.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

constexpr auto path_head_scanner::add(char c) noexcept -> void {
    if (m_seen == 0) {
        m_head.empty = false;
        m_head.starts_with_slash = c == '/';
    } else if (m_seen == 1) {
        m_head.starts_with_double_slash = m_head.starts_with_slash && c == '/';
    }
    if (m_seen < 2) {
        ++m_seen;
    }
    if (!m_first_segment_ended) {
        if (c == '/') {
            m_first_segment_ended = true;
        } else if (c == ':') {
            m_head.colon_in_first_segment = true;
        }
    }
}

constexpr auto path_head_of(std::string_view path) noexcept -> path_head {
    path_head_scanner scanner;
    scanner.add(path);
    return scanner.head();
}

constexpr auto legality_prefix(bool has_scheme, bool has_authority, const path_head& head) noexcept
    -> std::string_view {
    if (has_authority) {
        return !head.empty && !head.starts_with_slash ? "/" : "";
    }
    if (head.starts_with_double_slash) {
        return "/.";
    }
    if (!has_scheme && !head.starts_with_slash && head.colon_in_first_segment) {
        return "./";
    }
    return "";
}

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

inline auto remove_dot_segments(std::string_view path) -> std::string {
    std::string out;
    out.resize_and_overwrite(path.size(),
        [path](char* buffer, std::size_t) noexcept -> std::size_t { return remove_dot_segments_to(path, buffer); });
    return out;
}

constexpr auto remove_dot_segments_to(std::string_view path, char* out) noexcept -> std::size_t {
    // Never more than the bytes read so far, so copying forward is safe when `out` is where the path starts.
    std::size_t length = 0;
    // With the '/' before it, if any.
    const auto remove_last_segment = [out, &length]() noexcept -> void {
        const std::size_t slash = std::string_view{out, length}.rfind('/');
        length = slash == std::string_view::npos ? 0 : slash;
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
            out[length++] = '/';
            break;
        } else if (in.starts_with("/../")) {
            remove_last_segment();
            i += 3;
        } else if (in == "/..") {
            remove_last_segment();
            out[length++] = '/';
            break;
        } else if (in == "." || in == "..") {
            break;
        } else {
            // The first segment, with the '/' before it if any.
            const std::size_t slash = find_char(path, '/', in[0] == '/' ? i + 1 : i);
            const std::size_t segment_end = slash == std::string_view::npos ? path.size() : slash;
            for (; i < segment_end; ++i) {
                out[length++] = path[i];
            }
        }
    }
    return length;
}

constexpr auto has_dot_segments(std::string_view path) noexcept -> bool {
    std::size_t begin = 0;
    while (begin <= path.size()) {
        const std::size_t slash = find_char(path, '/', begin);
        const std::size_t end = slash == std::string_view::npos ? path.size() : slash;
        const std::string_view segment = path.substr(begin, end - begin);
        if (segment == "." || segment == "..") {
            return true;
        }
        begin = end + 1;
    }
    return false;
}

} // namespace uripp::detail
