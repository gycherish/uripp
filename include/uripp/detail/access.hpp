#pragma once

#include <utility>

namespace uripp::detail {

/// Opens to the library the private constructors that take text it has already validated, and the offset table of a
/// URI object.
struct access {
    /// Constructs a `T` from `args` with a constructor of `T` that may be private.
    template <class T, class... Args>
    [[nodiscard]] static constexpr auto construct(Args&&... args) noexcept(noexcept(T{std::forward<Args>(args)...}))
        -> T {
        return T{std::forward<Args>(args)...};
    }

    /// Only for an object with the same text.
    template <class Uri> [[nodiscard]] static constexpr auto offsets_of(const Uri& uri) noexcept {
        return uri.m_offsets;
    }
};

} // namespace uripp::detail
