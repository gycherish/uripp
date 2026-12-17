#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/arrow_proxy.hpp"
#include "uripp/detail/params.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace uripp {

class params_view;

} // namespace uripp

// Declared before the view is defined, so that no use inside its definition sees the primary templates.
// The view refers to the URI text, so its iterators stay valid after the view is gone.
template <> inline constexpr bool std::ranges::enable_borrowed_range<uripp::params_view> = true;
// The view is cheap to copy and does not own the text.
template <> inline constexpr bool std::ranges::enable_view<uripp::params_view> = true;

namespace uripp {

/// One query parameter. Every original form is a part of the query text, which must outlive it. Only the library
/// makes one, from a query it has validated: the iterators of params_view give them.
class param_view {
public:
    constexpr param_view() noexcept = default;

    /// The original form of the whole parameter, such as "a=1"; data() points to it in the query.
    [[nodiscard]] constexpr auto text() const noexcept -> std::string_view { return m_text; }

    /// The original form of the key: the text before the first '='.
    [[nodiscard]] constexpr auto key() const noexcept -> std::string_view { return m_text.substr(0, m_key_size); }

    /// Whether the parameter has a '='. "a" has no value; "a=" has an empty one.
    [[nodiscard]] constexpr auto has_value() const noexcept -> bool { return m_key_size < m_text.size(); }

    /// The original form of the value: the text after the first '='; empty when there is no value.
    [[nodiscard]] constexpr auto value() const noexcept -> std::string_view {
        if (!has_value()) {
            return std::string_view{m_text.data() + m_text.size(), 0};
        }
        return std::string_view{m_text.data() + m_key_size + 1, m_text.size() - m_key_size - 1};
    }

    /// The decoded key; '+' is a space when the rules of its params_view say so.
    [[nodiscard]] auto decoded_key() const -> std::string { return detail::decode_valid(key(), m_plus_as_space); }

    /// The decoded value; '+' is a space when the rules of its params_view say so.
    [[nodiscard]] auto decoded_value() const -> std::string { return detail::decode_valid(value(), m_plus_as_space); }

private:
    friend struct detail::access;

    /// The parameter `text` of a validated query, whose key is its first `key_size` bytes, decoded with
    /// `plus_as_space`.
    constexpr param_view(std::string_view text, std::size_t key_size, bool plus_as_space) noexcept
        : m_text{text}, m_key_size{key_size}, m_plus_as_space{plus_as_space} {}

    std::string_view m_text{};
    std::size_t m_key_size{};
    bool m_plus_as_space{};
};

/// The parameters of a query (RFC 3986 section 3.4 read as a list): an empty query has none; otherwise there is one
/// more parameter than separators, empty ones included, and each splits into key and value at its first '='.
/// The view and its iterators refer to the URI text, not to the view, and are valid while the text is. Nothing but
/// to_vector(), get_or() and the decoded forms allocates. Only the library makes a view of a query, which it has
/// validated: params() of a URI gives one.
class params_view {
public:
    class iterator {
    public:
        using value_type = param_view;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::bidirectional_iterator_tag;
        /// The elements are values, not references, so only an input iterator in the C++17 sense: std::prev and a
        /// negative std::advance need not work, while --it and std::ranges::prev do.
        using iterator_category = std::input_iterator_tag;

        constexpr iterator() noexcept = default;

        [[nodiscard]] constexpr auto operator*() const noexcept -> param_view {
            return detail::access::construct<param_view>(
                std::string_view{m_query.data() + m_begin, m_end - m_begin}, m_key_end - m_begin, m_plus_as_space);
        }

        [[nodiscard]] constexpr auto operator->() const noexcept -> detail::arrow_proxy<param_view> { return {**this}; }

        constexpr auto operator++() noexcept -> iterator&;

        constexpr auto operator++(int) noexcept -> iterator;

        /// Steps to the previous parameter, scanning left from the separator before this one, or from the end of the
        /// query at end(), to the separator before that; it takes time linear in the size of that parameter.
        /// Precondition: the iterator is not begin(), checked by assert; without it, the iterator stays as it is.
        constexpr auto operator--() noexcept -> iterator&;

        constexpr auto operator--(int) noexcept -> iterator;

        friend constexpr auto operator==(const iterator& a, const iterator& b) noexcept -> bool {
            return a.m_begin == b.m_begin;
        }

    private:
        friend class params_view;

        /// The parameter that starts at `begin`; the end iterator when `begin` is past the end of the query.
        constexpr iterator(std::string_view query, std::size_t begin, const query_rules& rules) noexcept
            : m_query{query}, m_begin{begin}, m_semicolon{rules.semicolon_separator},
              m_plus_as_space{rules.plus_as_space} {
            find_end();
        }

        /// Finds the end of the parameter that starts at m_begin, and its first '='.
        constexpr auto find_end() noexcept -> void;

        std::string_view m_query{};
        /// The start of the parameter; the size of the query plus one at the end.
        std::size_t m_begin{};
        std::size_t m_end{};
        std::size_t m_key_end{};
        bool m_semicolon{};
        bool m_plus_as_space{};
    };

    /// The view of the empty query: no parameters.
    constexpr params_view() noexcept = default;

    [[nodiscard]] constexpr auto begin() const noexcept -> iterator {
        return iterator{m_query, m_query.empty() ? m_query.size() + 1 : 0, m_rules};
    }

    [[nodiscard]] constexpr auto end() const noexcept -> iterator {
        return iterator{m_query, m_query.size() + 1, m_rules};
    }

    /// Whether there are no parameters: the query is empty.
    [[nodiscard]] constexpr auto empty() const noexcept -> bool { return m_query.empty(); }

    /// The number of parameters, counted anew on each call.
    [[nodiscard]] constexpr auto size() const noexcept -> std::size_t;

    /// Parameter `i`, found by a linear scan. Precondition: i < size(), checked by assert; without it, the result is
    /// the empty parameter at the end of the query.
    [[nodiscard]] constexpr auto operator[](std::size_t i) const noexcept -> param_view;

    /// The first parameter whose decoded key equals `key`, a decoded byte string; end() when there is none.
    [[nodiscard]] constexpr auto find(std::string_view key) const noexcept -> iterator;

    /// The last parameter whose decoded key equals `key`; end() when there is none. It compares from the end backwards,
    /// in time linear in the size of the query from that parameter on.
    [[nodiscard]] constexpr auto find_last(std::string_view key) const noexcept -> iterator;

    /// A lazy bidirectional range of the parameters whose decoded key equals `key`; `key` must outlive the range. It
    /// caches its begin(), so the variable that holds it cannot be const.
    [[nodiscard]] constexpr auto find_all(std::string_view key) const {
        return std::views::filter(*this, [key, rules = m_rules](const param_view& param) -> bool {
            return detail::param_key_equals(param.key(), key, rules);
        });
    }

    /// The number of parameters whose decoded key equals `key`.
    [[nodiscard]] constexpr auto count(std::string_view key) const noexcept -> std::size_t;

    /// Whether a parameter's decoded key equals `key`.
    [[nodiscard]] constexpr auto contains(std::string_view key) const noexcept -> bool { return find(key) != end(); }

    /// The decoded value of find(key), '+' decoded by the rules; an empty string when that parameter has no value; a
    /// copy of `fallback`, not decoded, when no key equals `key`. It allocates only the result.
    [[nodiscard]] auto get_or(std::string_view key, std::string_view fallback = {}) const -> std::string;

    /// All the parameters. Fails with too_many_params when there are more than max_params. It counts them first, then
    /// allocates once.
    [[nodiscard]] auto to_vector() const -> result<std::vector<param_view>>;

private:
    friend struct detail::access;
    friend class params_ref;

    /// The view of a query the library has validated, split and decoded by `rules`.
    constexpr params_view(std::string_view query, const query_rules& rules) noexcept : m_query{query}, m_rules{rules} {}

    /// The parameter that starts `offset` bytes into the query; end() when none does.
    [[nodiscard]] constexpr auto param_at(std::size_t offset) const noexcept -> iterator {
        const bool starts_param = !empty() && offset <= m_query.size() &&
            (offset == 0 || detail::is_param_separator(m_query[offset - 1], m_rules.semicolon_separator));
        return starts_param ? iterator{m_query, offset, m_rules} : end();
    }

    std::string_view m_query{};
    query_rules m_rules{};
};

} // namespace uripp

#include "uripp/impl/params_view.ipp"
