#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

/// What legality_prefix needs to know of a path.
struct path_head {
    bool empty{true};
    bool starts_with_slash{};
    bool starts_with_double_slash{};
    /// The bytes before the first '/', all of them when there is none, contain ':'.
    bool colon_in_first_segment{};
};

/// Finds the head of a path from its bytes, given one at a time from the left, without the path in one piece.
class path_head_scanner {
public:
    constexpr auto add(char c) noexcept -> void {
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

    /// Whether more bytes cannot change the head: two bytes and the first '/' have been seen.
    [[nodiscard]] constexpr auto done() const noexcept -> bool { return m_seen == 2 && m_first_segment_ended; }

    [[nodiscard]] constexpr auto head() const noexcept -> path_head { return m_head; }

private:
    path_head m_head{};
    std::size_t m_seen{};
    bool m_first_segment_ended{};
};

constexpr auto path_head_of(std::string_view path) noexcept -> path_head {
    path_head_scanner scanner;
    for (std::size_t i = 0; i < path.size() && !scanner.done(); ++i) {
        scanner.add(path[i]);
    }
    return scanner.head();
}

/// The text to put before a path so that the assembled URI reference parses back into the same components:
/// "/" when there is an authority and the path is neither empty nor starts with '/'; "/." when there is no authority
/// and the path starts with "//"; "./" when there is neither a scheme nor an authority, the path does not start with
/// '/', and its first segment contains ':'; otherwise the empty string. The three cases exclude one another.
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

constexpr auto legality_prefix(bool has_scheme, bool has_authority, std::string_view path) noexcept
    -> std::string_view {
    return legality_prefix(has_scheme, has_authority, path_head_of(path));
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
