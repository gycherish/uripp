#pragma once

#include <utility>

namespace uripp::detail {

/// Opens to the library the private constructors that take text it has already validated, the offset table of a URI
/// object, and the rewrite of a URI value by its parts.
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

    /// Rewrites `uri` to `parts` as its own changes do: on failure it is unchanged.
    template <class Uri, class Parts> [[nodiscard]] static auto rewrite(Uri& uri, const Parts& parts) {
        return uri.rewrite(parts);
    }
};

} // namespace uripp::detail
