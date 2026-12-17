#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/path.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace uripp::detail {

constexpr auto saturating_add(std::size_t a, std::size_t b) noexcept -> std::size_t {
    constexpr std::size_t largest = std::numeric_limits<std::size_t>::max();
    return b > largest - a ? largest : a + b;
}

/// Gives the bytes of `bytes` encoded with `allowed` to `scanner`, from the left, until the scanner is done.
constexpr auto scan_encoded(
    std::string_view bytes, const charset& allowed, bool space_as_plus, path_head_scanner& scanner) noexcept -> void;

/// Writes the bytes of a group of segments or parameters, which the assembly takes as one generated piece. A proxy
/// makes one on its stack for one edit.
class piece_generator {
public:
    /// Writes the group at `out`, which has `length` writable bytes that do not overlap the text being rewritten.
    /// It writes no more than `length` bytes, and fills with spaces what the group does not: the group gives `length`
    /// bytes unless it changed since it was measured, and a space is invalid everywhere in a URI, so the reparse then
    /// fails.
    virtual auto write(char* out, std::size_t length) const noexcept -> void = 0;

    /// Gives the bytes it writes to `scanner`, from the left, until the scanner is done.
    virtual auto scan(path_head_scanner& scanner) const noexcept -> void = 0;

protected:
    piece_generator() = default;
    piece_generator(const piece_generator&) = default;
    piece_generator(piece_generator&&) = default;
    auto operator=(const piece_generator&) -> piece_generator& = default;
    auto operator=(piece_generator&&) -> piece_generator& = default;
    ~piece_generator() = default;
};

/// A part of an assembled text: text written as it is, bytes written percent-encoded, or a group that a
/// piece_generator writes. It refers to its source, which must stay valid while it is used.
class piece {
public:
    constexpr piece() noexcept = default;

    constexpr explicit piece(std::string_view text) noexcept : m_source{text}, m_length{text.size()} {}

    /// The piece refers to `allowed`, which must outlive it.
    [[nodiscard]] static constexpr auto encoded(
        std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept -> piece;

    static auto encoded(std::string_view bytes, const charset&& allowed, bool space_as_plus) -> piece = delete;

    /// The `length` bytes that `generator` writes; `independent` when none of them is read from the text being
    /// rewritten, so that it can be rewritten in place.
    [[nodiscard]] static constexpr auto generated(
        const piece_generator& generator, std::size_t length, bool independent) noexcept -> piece;

    /// The largest std::size_t when the length does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t { return m_length; }

    [[nodiscard]] constexpr auto is_encoded() const noexcept -> bool { return m_encoded; }

    [[nodiscard]] constexpr auto is_generated() const noexcept -> bool { return m_generator != nullptr; }

    /// The text, or the bytes to encode; empty for a generated piece.
    [[nodiscard]] constexpr auto source() const noexcept -> std::string_view { return m_source; }

    /// Whether writing it reads none of the bytes of `text`.
    [[nodiscard]] auto independent_of(std::string_view text) const noexcept -> bool;

    /// Writes it at `out`, which has length() writable bytes that do not overlap the source, and returns the end.
    auto write(char* out) const noexcept -> char*;

    /// Gives the bytes it writes to `scanner`, from the left, until the scanner is done.
    constexpr auto scan(path_head_scanner& scanner) const noexcept -> void;

private:
    std::string_view m_source{};
    const piece_generator* m_generator{};
    std::size_t m_length{};
    const charset* m_allowed{};
    bool m_encoded{};
    bool m_space_as_plus{};
    bool m_independent{};
};

/// The head of the path that the pieces from `first` to `last` write, as path_head_of gives it, found without
/// writing the path.
constexpr auto head_of(const piece* first, const piece* last) noexcept -> path_head;

/// Fixed capacity, so that it never allocates.
class piece_list {
public:
    static constexpr std::size_t capacity = 8;

    constexpr piece_list() noexcept = default;

    constexpr piece_list(std::initializer_list<piece> list) noexcept {
        for (const piece& p : list) {
            push_back(p);
        }
    }

    /// Precondition: count() < capacity, checked by assert; without it, the piece is dropped.
    constexpr auto push_back(const piece& p) noexcept -> void;

    /// Under the precondition of push_back for each piece of `other`.
    constexpr auto append(const piece_list& other) noexcept -> void {
        for (const piece& p : other) {
            push_back(p);
        }
    }

    [[nodiscard]] constexpr auto begin() const noexcept -> const piece* { return m_items.data(); }

    [[nodiscard]] constexpr auto end() const noexcept -> const piece* { return m_items.data() + m_count; }

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    /// The largest std::size_t when the length does not fit one.
    [[nodiscard]] constexpr auto length() const noexcept -> std::size_t;

    /// The head of the path they write, as path_head_of gives it, found without writing the path.
    [[nodiscard]] constexpr auto head() const noexcept -> path_head { return head_of(begin(), end()); }

    /// Writes them at `out`, which has length() writable bytes that do not overlap their sources, and returns the end.
    auto write(char* out) const noexcept -> char*;

private:
    std::array<piece, capacity> m_items{};
    std::size_t m_count{};
};

/// One piece, which it holds, or the pieces of a piece_list, which it refers to: the list must outlive it. Small, so
/// that the components of an edit are cheap to make and to copy.
class piece_seq {
public:
    constexpr piece_seq() noexcept = default;

    constexpr piece_seq(const piece& p) noexcept : m_single{p}, m_count{1} {}

    constexpr explicit piece_seq(const piece_list& list) noexcept : m_list{&list} {}

    explicit piece_seq(const piece_list&& list) = delete;

    [[nodiscard]] constexpr auto begin() const noexcept -> const piece* {
        return m_list != nullptr ? m_list->begin() : &m_single;
    }

    [[nodiscard]] constexpr auto end() const noexcept -> const piece* {
        return m_list != nullptr ? m_list->end() : &m_single + m_count;
    }

    /// As piece_list::head.
    [[nodiscard]] constexpr auto head() const noexcept -> path_head { return head_of(begin(), end()); }

private:
    piece m_single{};
    std::size_t m_count{};
    const piece_list* m_list{};
};

/// @name Groups
/// A group of segments or parameters is in contiguous storage of known size. Its elements are of the types listed
/// here, whose bytes are taken only through members that the standard declares noexcept and loops of the library's
/// own, so that writing a group never throws, whatever the standard library.
///@{

/// std::string_view, a std::basic_string<char> of any allocator, const char* or char*.
template <class T> inline constexpr bool is_text_element = false;
template <> inline constexpr bool is_text_element<std::string_view> = true;
template <class Allocator>
inline constexpr bool is_text_element<std::basic_string<char, std::char_traits<char>, Allocator>> = true;
template <> inline constexpr bool is_text_element<const char*> = true;
template <> inline constexpr bool is_text_element<char*> = true;

/// A text element, or a std::optional of one: std::nullopt is no value.
template <class T> inline constexpr bool is_value_element = is_text_element<T>;
template <class T> inline constexpr bool is_value_element<std::optional<T>> = is_text_element<T>;

/// A std::pair of a key and a value, each without its top-level const.
template <class T> inline constexpr bool is_param_element = false;
template <class K, class V>
inline constexpr bool is_param_element<std::pair<K, V>> =
    is_text_element<std::remove_const_t<K>> && is_value_element<std::remove_const_t<V>>;

/// Whether a group of `T` may hold a pointer, whose text is read up to and including its terminating NUL.
template <class T> inline constexpr bool reads_terminator = std::is_pointer_v<T>;
template <class T> inline constexpr bool reads_terminator<std::optional<T>> = std::is_pointer_v<T>;
template <class K, class V>
inline constexpr bool reads_terminator<std::pair<K, V>> =
    reads_terminator<std::remove_const_t<K>> || reads_terminator<std::remove_const_t<V>>;

template <class R> using group_element_t = std::remove_cvref_t<std::ranges::range_reference_t<R>>;

template <class R>
concept contiguous_group = std::ranges::contiguous_range<R> && std::ranges::sized_range<R>;

template <class R>
concept segment_group = contiguous_group<R> && is_text_element<group_element_t<R>>;

template <class R>
concept param_group = contiguous_group<R> && is_param_element<group_element_t<R>>;

/// A param_group, or a group of param_view, which is an original form.
template <class R>
concept raw_param_group = param_group<R> || (contiguous_group<R> && std::same_as<group_element_t<R>, param_view>);

/// The bytes of a text element. Precondition: a pointer is not null and points to a NUL-terminated text, checked by
/// assert; without it, a null pointer is the empty text.
template <class T>
requires is_text_element<T>
constexpr auto element_text(const T& element) noexcept -> std::string_view;

/// The delimiters that a group writes.
inline constexpr std::string_view segment_separator = "/";
inline constexpr std::string_view param_separator = "&";
inline constexpr std::string_view key_value_separator = "=";

/// What a run of the bytes of a group is.
enum class group_run : std::uint8_t {
    separator,
    segment,
    key,
    value,
};

/// Calls visit(bytes, kind) on each run of the bytes of `element`, in order, while it returns true; whether it went
/// through all of them.
template <class Element, class Visit>
constexpr auto visit_element(const Element& element, const Visit& visit) noexcept -> bool;

struct group_measure {
    std::size_t length{};
    /// No segment, key or value shares a byte with the text it was measured against, and no pointer is read up to
    /// the NUL after that text.
    bool independent{};
};

/// The generated piece of a group of `Element`s, which it reads in place: segments joined with '/', or parameters,
/// each its key, and '=' and its value when it has one, joined with '&'. Each segment, key and value is copied, or
/// encoded with one character set. The group must not change while the piece is used.
template <class Element> class group_generator final : public piece_generator {
public:
    /// The `count` elements from `first`, encoded with `allowed` and `space_as_plus` when `encode`. It refers to
    /// `allowed`, which must outlive it.
    constexpr group_generator(
        const Element* first, std::size_t count, const charset& allowed, bool encode, bool space_as_plus) noexcept
        : m_first{first}, m_count{count}, m_allowed{&allowed}, m_encode{encode}, m_space_as_plus{space_as_plus} {}

    group_generator(
        const Element* first, std::size_t count, const charset&& allowed, bool encode, bool space_as_plus) = delete;

    [[nodiscard]] constexpr auto count() const noexcept -> std::size_t { return m_count; }

    /// The first pass: `check(bytes, kind)`, which must not throw, validates each segment, key and value, and the
    /// first error it returns is the result; otherwise the saturated length that write() writes, and whether the
    /// group is independent of `text`.
    template <class Check>
    [[nodiscard]] auto measure(std::string_view text, const Check& check) const noexcept -> result<group_measure>;

    auto write(char* out, std::size_t length) const noexcept -> void override;

    auto scan(path_head_scanner& scanner) const noexcept -> void override;

private:
    /// Calls visit(bytes, kind) on each run of the bytes of the group, in order, while it returns true.
    template <class Visit> constexpr auto visit_runs(const Visit& visit) const noexcept -> void;

    [[nodiscard]] constexpr auto encodes(group_run kind) const noexcept -> bool {
        return m_encode && kind != group_run::separator;
    }

    /// How many bytes the run `bytes` of `kind` writes; the largest std::size_t when that does not fit one.
    [[nodiscard]] constexpr auto written_length(std::string_view bytes, group_run kind) const noexcept -> std::size_t {
        return encodes(kind) ? encoded_length(bytes, *m_allowed, m_space_as_plus) : bytes.size();
    }

    const Element* m_first{};
    std::size_t m_count{};
    const charset* m_allowed{};
    bool m_encode{};
    bool m_space_as_plus{};
};

///@}

} // namespace uripp::detail

#include "uripp/detail/impl/piece.ipp"
