#pragma once

#include <utility>

namespace uripp::detail {

/// The library's own way to the private parts of its types: the constructors that take text the library has already
/// parsed or validated, and so check nothing, and the offset table of a URI object. Each such type names `access` as
/// its friend; only the library calls it.
struct access {
    /// Constructs a `T` from `args` with a constructor of `T` that may be private; noexcept when that constructor is.
    template <class T, class... Args>
    [[nodiscard]] static constexpr auto construct(Args&&... args) noexcept(noexcept(T{std::forward<Args>(args)...}))
        -> T {
        return T{std::forward<Args>(args)...};
    }

    /// A copy of the offset table of a URI object, of any type derived from uri_base, for an object of the same text.
    template <class Uri> [[nodiscard]] static constexpr auto offsets_of(const Uri& uri) noexcept {
        return uri.m_offsets;
    }
};

} // namespace uripp::detail
