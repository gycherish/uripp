#pragma once

#include "uripp/detail/ascii.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace uripp::detail {

/// What legality_prefix needs to know of a path.
struct path_head {
    bool empty{true};
    bool starts_with_slash{};
    bool starts_with_double_slash{};
    bool colon_in_first_segment{};
};

/// Finds the head of a path from its bytes, given one at a time from the left, without the path in one piece.
class path_head_scanner {
public:
    constexpr auto add(char c) noexcept -> void;

    /// Gives the bytes of `bytes` from the left until done().
    constexpr auto add(std::string_view bytes) noexcept -> void {
        for (std::size_t i = 0; i < bytes.size() && !done(); ++i) {
            add(bytes[i]);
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

constexpr auto path_head_of(std::string_view path) noexcept -> path_head;

/// The text to put before a path so that the assembled reference parses back into the same components.
constexpr auto legality_prefix(bool has_scheme, bool has_authority, const path_head& head) noexcept -> std::string_view;

constexpr auto legality_prefix(bool has_scheme, bool has_authority, std::string_view path) noexcept
    -> std::string_view {
    return legality_prefix(has_scheme, has_authority, path_head_of(path));
}

/// RFC 3986 section 5.2.3. It allocates once.
auto merge_paths(bool base_has_authority, std::string_view base_path, std::string_view ref_path) -> std::string;

/// RFC 3986 section 5.2.4, byte for byte; nothing is decoded, so "%2E" is no dot. It runs in linear time and
/// allocates once.
auto remove_dot_segments(std::string_view path) -> std::string;

/// Writes remove_dot_segments(path) to `out`, which has room for path.size() bytes, and gives its length. `out` may be
/// path.data(): no byte is written over before it is read.
constexpr auto remove_dot_segments_to(std::string_view path, char* out) noexcept -> std::size_t;

/// Whether a segment of `path`, split at each '/', is "." or "..". Without one, remove_dot_segments gives the path
/// back unchanged; with one in a path that starts with '/', it gives a different path.
constexpr auto has_dot_segments(std::string_view path) noexcept -> bool;

} // namespace uripp::detail

#include "uripp/detail/impl/path.ipp"
