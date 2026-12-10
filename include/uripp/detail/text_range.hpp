#pragma once

#include <cassert>
#include <cstddef>
#include <functional>
#include <string_view>

namespace uripp::detail {

inline constexpr std::size_t no_position = std::string_view::npos;

/// The bytes [begin, end) of a text.
struct text_range {
    std::size_t begin{};
    std::size_t end{};

    friend constexpr auto operator==(const text_range& a, const text_range& b) noexcept -> bool = default;
};

/// Precondition: `range` lies in `text`.
constexpr auto slice(std::string_view text, const text_range& range) noexcept -> std::string_view {
    return std::string_view{text.data() + range.begin, range.end - range.begin};
}

/// std::less orders pointers into different objects, which the built-in < does not.
inline auto starts_in(std::string_view part, std::string_view text) noexcept -> bool {
    const std::less<> less;
    return !less(part.data(), text.data()) && less(part.data(), text.data() + text.size());
}

/// Whether `part` and `text` share a byte.
inline auto overlaps(std::string_view part, std::string_view text) noexcept -> bool {
    const std::less<> less;
    return !part.empty() && !text.empty() && less(part.data(), text.data() + text.size()) &&
        less(text.data(), part.data() + part.size());
}

/// Precondition: part.data() lies in [whole.data(), whole.data() + whole.size()], checked by assert.
inline auto offset_in(std::string_view whole, std::string_view part) noexcept -> std::size_t {
    assert(!std::less<>{}(part.data(), whole.data()) && !std::less<>{}(whole.data() + whole.size(), part.data()));
    return static_cast<std::size_t>(part.data() - whole.data());
}

} // namespace uripp::detail
