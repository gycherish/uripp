#pragma once

#include "uripp/detail/access.hpp"
#include "uripp/detail/arrow_proxy.hpp"
#include "uripp/detail/percent.hpp"
#include "uripp/error.hpp"
#include "uripp/types.hpp"

#include <cassert>
#include <cstddef>
#include <expected>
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
/// to_vector() and the decoded forms allocates. Only the library makes a view of a query, which it has validated:
/// params() of a URI gives one.
class params_view {
public:
    class iterator {
    public:
        using value_type = param_view;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::forward_iterator_tag;
        /// The elements are values, not references, so only an input iterator in the C++17 sense.
        using iterator_category = std::input_iterator_tag;

        constexpr iterator() noexcept = default;

        [[nodiscard]] constexpr auto operator*() const noexcept -> param_view {
            return detail::access::construct<param_view>(
                std::string_view{m_query.data() + m_begin, m_end - m_begin}, m_key_end - m_begin, m_plus_as_space);
        }

        [[nodiscard]] constexpr auto operator->() const noexcept -> detail::arrow_proxy<param_view> { return {**this}; }

        constexpr auto operator++() noexcept -> iterator& {
            const std::size_t n = m_query.size();
            m_begin = m_end == n ? n + 1 : m_end + 1;
            find_end();
            return *this;
        }

        constexpr auto operator++(int) noexcept -> iterator {
            const iterator old = *this;
            ++*this;
            return old;
        }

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
        constexpr auto find_end() noexcept -> void {
            const std::size_t n = m_query.size();
            if (m_begin > n) {
                m_end = m_begin;
                m_key_end = m_begin;
                return;
            }
            const char* const p = m_query.data();
            std::size_t key_end = std::string_view::npos;
            std::size_t i = m_begin;
            for (; i < n; ++i) {
                const char c = p[i];
                if (c == '&' || (m_semicolon && c == ';')) {
                    break;
                }
                if (c == '=' && key_end == std::string_view::npos) {
                    key_end = i;
                }
            }
            m_end = i;
            m_key_end = key_end == std::string_view::npos ? i : key_end;
        }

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
    [[nodiscard]] constexpr auto size() const noexcept -> std::size_t {
        if (empty()) {
            return 0;
        }
        std::size_t count = 1;
        for (const char c : m_query) {
            if (is_separator(c)) {
                ++count;
            }
        }
        return count;
    }

    /// Parameter `i`, found by a linear scan. Precondition: i < size(), checked by assert; without it, the result is
    /// the empty parameter at the end of the query.
    [[nodiscard]] constexpr auto operator[](std::size_t i) const noexcept -> param_view {
        const iterator last = end();
        iterator it = begin();
        for (std::size_t k = 0; k < i && it != last; ++k) {
            ++it;
        }
        assert(it != last);
        if (it == last) {
            return detail::access::construct<param_view>(
                std::string_view{m_query.data() + m_query.size(), 0}, std::size_t{0}, m_rules.plus_as_space);
        }
        return *it;
    }

    /// The first parameter whose decoded key equals `key`, a decoded byte string; end() when there is none.
    [[nodiscard]] constexpr auto find(std::string_view key) const noexcept -> iterator {
        const iterator last = end();
        for (iterator it = begin(); it != last; ++it) {
            if (key_matches(it->key(), key, m_rules)) {
                return it;
            }
        }
        return last;
    }

    /// A lazy forward range of the parameters whose decoded key equals `key`, for a range-based for loop.
    [[nodiscard]] constexpr auto find_all(std::string_view key) const {
        return std::views::filter(*this,
            [key, rules = m_rules](const param_view& param) -> bool { return key_matches(param.key(), key, rules); });
    }

    /// Whether a parameter's decoded key equals `key`.
    [[nodiscard]] constexpr auto contains(std::string_view key) const noexcept -> bool { return find(key) != end(); }

    /// All the parameters. Fails with too_many_params when there are more than max_params. It counts them first, then
    /// allocates once.
    [[nodiscard]] auto to_vector() const -> result<std::vector<param_view>> {
        const iterator last = end();
        std::size_t count = 0;
        for (iterator it = begin(); it != last; ++it) {
            if (count == m_rules.max_params) {
                return std::unexpected{uripp::error::too_many_params};
            }
            ++count;
        }
        std::vector<param_view> params;
        params.reserve(count);
        for (iterator it = begin(); it != last; ++it) {
            params.push_back(*it);
        }
        return params;
    }

private:
    friend struct detail::access;

    /// The view of a query the library has validated, split and decoded by `rules`.
    constexpr params_view(std::string_view query, const query_rules& rules) noexcept : m_query{query}, m_rules{rules} {}

    /// Whether the raw key of a parameter, decoded under `rules`, equals the decoded byte string `key`.
    [[nodiscard]] static constexpr auto key_matches(
        std::string_view raw_key, std::string_view key, const query_rules& rules) noexcept -> bool {
        return detail::decoded_equals(raw_key, key, rules.plus_as_space, rules.case_insensitive_keys);
    }

    [[nodiscard]] constexpr auto is_separator(char c) const noexcept -> bool {
        return c == '&' || (m_rules.semicolon_separator && c == ';');
    }

    std::string_view m_query{};
    query_rules m_rules{};
};

} // namespace uripp
