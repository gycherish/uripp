#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace uripp {

/// A set of byte values 0 to 255: the bytes that may appear without percent-encoding.
class charset {
public:
    constexpr charset() noexcept = default;

    /// The set of the bytes of `chars`.
    constexpr explicit charset(std::string_view chars) noexcept {
        for (const char c : chars) {
            const auto b = static_cast<unsigned char>(c);
            m_words[b / 64] |= std::uint64_t{1} << (b % 64);
        }
    }

    /// Whether the byte, taken as unsigned char, is in the set.
    [[nodiscard]] constexpr auto contains(char c) const noexcept -> bool {
        const auto b = static_cast<unsigned char>(c);
        return ((m_words[b / 64] >> (b % 64)) & 1U) != 0;
    }

    friend constexpr auto operator|(const charset& a, const charset& b) noexcept -> charset {
        charset result;
        for (std::size_t i = 0; i < 4; ++i) {
            result.m_words[i] = a.m_words[i] | b.m_words[i];
        }
        return result;
    }

    /// The difference: the bytes in `a` and not in `b`.
    friend constexpr auto operator-(const charset& a, const charset& b) noexcept -> charset {
        charset result;
        for (std::size_t i = 0; i < 4; ++i) {
            result.m_words[i] = a.m_words[i] & ~b.m_words[i];
        }
        return result;
    }

    friend constexpr auto operator==(const charset& a, const charset& b) noexcept -> bool = default;

private:
    // Byte b is bit b % 64 of m_words[b / 64]. A built-in array: built-in subscript is not a function call, so it
    // adds no constant-evaluation steps, unlike std::array::operator[].
    std::uint64_t m_words[4]{}; // NOLINT(modernize-avoid-c-arrays)
};

/// RFC 5234 ALPHA: the ASCII letters.
inline constexpr charset alpha_chars{"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"};
/// RFC 5234 DIGIT.
inline constexpr charset digit_chars{"0123456789"};
/// RFC 5234 HEXDIG, whose letters RFC 3986 takes in either case.
inline constexpr charset hexdig_chars{"0123456789ABCDEFabcdef"};
/// RFC 3986 unreserved: letters, digits and "-._~".
inline constexpr charset unreserved_chars = alpha_chars | digit_chars | charset{"-._~"};
/// RFC 3986 gen-delims.
inline constexpr charset gen_delim_chars{":/?#[]@"};
/// RFC 3986 sub-delims.
inline constexpr charset sub_delim_chars{"!$&'()*+,;="};
/// The bytes of an RFC 3986 scheme after its first byte, which must be in alpha_chars.
inline constexpr charset scheme_chars = alpha_chars | digit_chars | charset{"+-."};
/// The bytes of RFC 3986 pchar that appear unencoded: unreserved, sub-delims, ':' and '@'.
inline constexpr charset pchars = unreserved_chars | sub_delim_chars | charset{":@"};
inline constexpr charset userinfo_chars = unreserved_chars | sub_delim_chars | charset{":"};
inline constexpr charset user_chars = unreserved_chars | sub_delim_chars;
inline constexpr charset password_chars = unreserved_chars | sub_delim_chars | charset{":"};
/// The bytes of a host name (RFC 3986 reg-name) that appear unencoded.
inline constexpr charset host_name_chars = unreserved_chars | sub_delim_chars;
inline constexpr charset path_chars = pchars | charset{"/"};
/// The bytes of one path segment: '/' is not among them.
inline constexpr charset segment_chars = pchars;
/// RFC 3986 segment-nz-nc: the bytes of the first segment of a relative-path reference, where ':' is not allowed.
inline constexpr charset segment_nc_chars = pchars - charset{":"};
inline constexpr charset query_chars = pchars | charset{"/?"};
/// The bytes of a query parameter's key or value when only '&' separates parameters. When ';' separates them too,
/// use `param_chars - charset{";"}`.
inline constexpr charset param_chars = query_chars - charset{"&=+"};
inline constexpr charset fragment_chars = pchars | charset{"/?"};
/// The bytes of the address of an RFC 3986 IPvFuture, after its '.'.
inline constexpr charset ipvfuture_chars = unreserved_chars | sub_delim_chars | charset{":"};

} // namespace uripp
