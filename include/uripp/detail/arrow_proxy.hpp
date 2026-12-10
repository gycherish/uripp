#pragma once

namespace uripp::detail {

/// What operator-> returns for an iterator whose elements are values: it keeps the element alive until the end of
/// the full expression.
template <class T> struct arrow_proxy {
    T value{};

    [[nodiscard]] constexpr auto operator->() const noexcept -> const T* { return &value; }
};

} // namespace uripp::detail
