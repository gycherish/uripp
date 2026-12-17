#pragma once

#include "uripp/detail/assemble.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

namespace uripp::detail {

inline auto write_layout(std::string& out, const layout& plan) -> void {
    out.resize_and_overwrite(plan.length(), [&plan](char* buffer, std::size_t size) noexcept -> std::size_t {
        plan.write(buffer);
        return size;
    });
}

inline auto parse_assembled(std::string_view text, [[maybe_unused]] const component_extents& extents) noexcept
    -> result<offset_table> {
    const result<offset_table> offsets = parse_offsets(text, grammar::uri_reference, max_length);
    assert(offsets.has_value());
    assert(!offsets.has_value() || extents_of(*offsets, text.size()) == extents);
    return offsets;
}

inline auto reparse_in_place(std::string& text, const component_extents& extents) noexcept -> result<offset_table> {
    const result<offset_table> offsets = parse_assembled(text, extents);
    if (!offsets) {
        text.clear();
    }
    return offsets;
}

inline auto grown_capacity(const std::string& text, std::size_t size) noexcept -> std::size_t {
    const std::size_t capacity = text.capacity();
    if (size <= capacity) {
        return capacity;
    }
    return std::max(size, std::min({capacity + (capacity / 2), max_length, text.max_size()}));
}

template <class Write>
auto rewrite_in_new_buffer(std::string& text, std::size_t size, const component_extents& extents, const Write& write)
    -> result<offset_table> {
    std::string out;
    out.reserve(grown_capacity(text, size));
    out.resize_and_overwrite(size, [&write](char* buffer, std::size_t n) noexcept -> std::size_t {
        write(buffer);
        return n;
    });
    const result<offset_table> offsets = parse_assembled(out, extents);
    if (offsets) {
        text.swap(out);
    }
    return offsets;
}

inline auto concat(const uri_parts& parts) -> concatenated {
    const layout plan{parts};
    concatenated out{.text = {}, .components = plan.extents()};
    write_layout(out.text, plan);
    return out;
}

inline auto assemble(const uri_parts& parts) -> result<assembled> {
    const layout plan{parts};
    if (const result<std::uint32_t> fits = to_offset(plan.length(), error::result_too_long); !fits) {
        return std::unexpected{fits.error()};
    }
    std::string text;
    write_layout(text, plan);
    const result<offset_table> offsets = parse_assembled(text, plan.extents());
    if (!offsets) {
        return std::unexpected{offsets.error()};
    }
    return assembled{.text = std::move(text), .offsets = *offsets};
}

inline auto rewrite(std::string& text, const uri_parts& parts) -> result<offset_table> {
    const layout plan{parts};
    const std::size_t size = plan.length();
    if (const result<std::uint32_t> fits = to_offset(size, error::result_too_long); !fits) {
        return std::unexpected{fits.error()};
    }

    // A kept item takes its bytes from the text, at from[k]; any other item is new.
    std::array<std::size_t, layout::capacity> from{};
    bool in_place = size <= text.capacity();
    std::size_t kept_end = 0;
    for (std::size_t k = 0; k < plan.count(); ++k) {
        const piece& p = *plan[k].content;
        from[k] = no_position;
        if (!p.is_encoded() && !p.is_generated() && starts_in(p.source(), text)) {
            from[k] = offset_in(text, p.source());
            assert(from[k] + p.length() <= text.size());
            in_place = in_place && from[k] >= kept_end;
            kept_end = from[k] + p.length();
        } else {
            // A new item is written after every kept item has moved, so it must not read the text.
            in_place = in_place && p.independent_of(text);
        }
    }
    if (!in_place) {
        return rewrite_in_new_buffer(
            text, size, plan.extents(), [&plan](char* buffer) noexcept -> void { plan.write(buffer); });
    }

    text.resize_and_overwrite(std::max(text.size(), size), [&](char* buffer, std::size_t) noexcept -> std::size_t {
        // Each kept item is read before anything is written over it: those that move left go first, from the left;
        // those that move right next, from the right; the new items last.
        for (std::size_t k = 0; k < plan.count(); ++k) {
            if (from[k] != no_position && plan[k].at <= from[k]) {
                std::memmove(buffer + plan[k].at, buffer + from[k], plan[k].content->length());
            }
        }
        for (std::size_t k = plan.count(); k-- > 0;) {
            if (from[k] != no_position && plan[k].at > from[k]) {
                std::memmove(buffer + plan[k].at, buffer + from[k], plan[k].content->length());
            }
        }
        for (std::size_t k = 0; k < plan.count(); ++k) {
            if (from[k] == no_position) {
                plan[k].content->write(buffer + plan[k].at);
            }
        }
        return size;
    });
    return reparse_in_place(text, plan.extents());
}

} // namespace uripp::detail
