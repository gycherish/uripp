#pragma once

#include "uripp/percent_encoding.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace uripp {

inline auto encode(std::string_view bytes, const charset& allowed, encode_options options) -> std::string {
    std::string out(detail::encoded_length(bytes, allowed, options.space_as_plus), '\0');
    [[maybe_unused]] const char* const end = detail::encode_into(out.data(), bytes, allowed, options.space_as_plus);
    assert(end == out.data() + out.size());
    return out;
}

constexpr auto encode(std::span<char> out, std::string_view bytes, const charset& allowed,
    encode_options options) noexcept -> result<std::size_t> {
    if !consteval {
        assert(!detail::buffer_overlaps(out, bytes));
    }
    const std::size_t length = detail::encoded_length(bytes, allowed, options.space_as_plus);
    if (length > out.size()) {
        return std::unexpected{error::no_space};
    }
    [[maybe_unused]] const char* const end = detail::encode_into(out.data(), bytes, allowed, options.space_as_plus);
    assert(end == out.data() + length);
    return length;
}

constexpr auto decoded_size(std::string_view text) noexcept -> result<std::size_t> {
    const detail::decoded_measure measure = detail::measure_decoded(text);
    if (!measure.valid) {
        return std::unexpected{error::invalid_percent_encoding};
    }
    return measure.length;
}

inline auto decode(std::string_view text, decode_options options) -> result<std::string> {
    const result<std::size_t> length = decoded_size(text);
    if (!length) {
        return std::unexpected{length.error()};
    }
    std::string out(*length, '\0');
    [[maybe_unused]] const char* const end = detail::decode_into(out.data(), text, options.plus_as_space);
    assert(end == out.data() + out.size());
    return out;
}

constexpr auto decode(std::span<char> out, std::string_view text, decode_options options) noexcept
    -> result<std::size_t> {
    if !consteval {
        assert(out.data() == text.data() || !detail::buffer_overlaps(out, text));
    }
    // Every check that can fail comes before the first write, so a failure leaves `out` unchanged.
    const result<std::size_t> length = decoded_size(text);
    if (!length) {
        return std::unexpected{length.error()};
    }
    if (*length > out.size()) {
        return std::unexpected{error::no_space};
    }
    [[maybe_unused]] const char* const end = detail::decode_into(out.data(), text, options.plus_as_space);
    assert(end == out.data() + *length);
    return *length;
}

constexpr auto validate(std::string_view text, const charset& allowed) noexcept -> result<void> {
    const result<std::size_t> end = detail::skip_allowed(text, 0, allowed);
    if (!end) {
        return std::unexpected{end.error()};
    }
    if (*end != text.size()) {
        return std::unexpected{error::invalid_character};
    }
    return {};
}

} // namespace uripp
