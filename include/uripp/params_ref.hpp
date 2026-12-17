#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/params.hpp"
#include "uripp/detail/piece.hpp"
#include "uripp/detail/text_range.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/percent_encoding.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace uripp {

class uri;

/// The parameters of the query of a URI value, to read and to edit; params(rules) of a non-const uri gives one, and
/// splits, compares and encodes by those rules. It refers to the value, which must outlive it, and holds nothing
/// else but the rules: every operation reads the query as it is then. Any change to the value, through the proxy or
/// not, invalidates the iterators taken before it; an edit returns an iterator into the new query. Reading is as
/// params_view reads.
///
/// A value of std::nullopt writes the key alone, without '='; an empty value writes "key=". New parameters are
/// joined with '&'; the parameters left alone keep their text and their separators. An edit that would leave a single
/// empty parameter leaves none, as an empty query has no parameters: it returns end(). Erasing, and replacing or
/// assigning with an empty group, removes the query with its '?' when it leaves the query empty; any other edit that
/// leaves the query empty keeps the '?'.
class params_ref {
public:
    using iterator = params_view::iterator;

    [[nodiscard]] auto begin() const noexcept -> iterator { return current().begin(); }

    [[nodiscard]] auto end() const noexcept -> iterator { return current().end(); }

    /// Whether there are no parameters: the query is missing or empty.
    [[nodiscard]] auto empty() const noexcept -> bool { return current().empty(); }

    /// @copydoc params_view::size()
    [[nodiscard]] auto size() const noexcept -> std::size_t { return current().size(); }

    /// @copydoc params_view::operator[]
    [[nodiscard]] auto operator[](std::size_t i) const noexcept -> param_view { return current()[i]; }

    /// @copydoc params_view::find
    [[nodiscard]] auto find(std::string_view key) const noexcept -> iterator { return current().find(key); }

    /// @copydoc params_view::find_last
    [[nodiscard]] auto find_last(std::string_view key) const noexcept -> iterator { return current().find_last(key); }

    /// A lazy bidirectional range of the parameters whose decoded key equals `key`, valid until the value changes;
    /// `key` must outlive the range.
    [[nodiscard]] auto find_all(std::string_view key) const { return current().find_all(key); }

    /// @copydoc params_view::count
    [[nodiscard]] auto count(std::string_view key) const noexcept -> std::size_t { return current().count(key); }

    /// @copydoc params_view::contains
    [[nodiscard]] auto contains(std::string_view key) const noexcept -> bool { return current().contains(key); }

    /// @copydoc params_view::get_or
    [[nodiscard]] auto get_or(std::string_view key, std::string_view fallback = {}) const -> std::string {
        return current().get_or(key, fallback);
    }

    /// @copydoc params_view::to_vector()
    [[nodiscard]] auto to_vector() const -> result<std::vector<param_view>> { return current().to_vector(); }

    /// @name Editing
    /// Each `pos`, `first` and `last` must be an iterator of the query as it is now, end() included, checked by
    /// assert; `first` must not come after `last`, also checked by assert, and without it the range counts as empty.
    /// An original key must be query characters and valid "%XX" without a separator or '='; an original value, without
    /// a separator; otherwise invalid_character or invalid_percent_encoding. A decoded key or value is encoded with
    /// param_chars, without ';' too when it separates, and a space is written '+' with plus_as_space. On failure the
    /// value is unchanged.
    ///
    /// A group is a std::initializer_list of pairs, as in `{{"a", "1"}, {"b", std::nullopt}}`, or a range in
    /// contiguous storage of known size, such as a std::vector, a std::array or a std::span, whose elements are
    /// std::pair<K, V>: K, without its top-level const, is std::string_view, std::basic_string<char> of any
    /// allocator, const char* or char*, and V is one of those or a std::optional of one. The original forms also take
    /// a group of param_view, such as the to_vector() of another query. Other ranges do not compile: copy them into a
    /// std::vector first, as std::ranges::to<std::vector>() does for a std::map. A pointer must not be null and must
    /// point to a NUL-terminated text. The group is assembled once, and its elements are read twice, so they must not
    /// change during the call. When an element shares bytes with the value's text, the edit writes into a new buffer,
    /// which allocates once.
    ///@{

    /// Appends a parameter; returns the iterator to it.
    [[nodiscard]] auto append(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
        return insert(end(), key, value);
    }

    /// Appends the parameters of `group`; returns the iterator to the first of them, or end() when the group is empty.
    [[nodiscard]] auto append(std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group)
        -> result<iterator> {
        return insert(end(), group);
    }

    template <detail::raw_param_group R> [[nodiscard]] auto append(R&& group) -> result<iterator> {
        return insert_group(end(), group, false);
    }

    [[nodiscard]] auto append_decoded(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
        return insert_decoded(end(), key, value);
    }

    [[nodiscard]] auto append_decoded(
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<iterator> {
        return insert_decoded(end(), group);
    }

    template <detail::param_group R> [[nodiscard]] auto append_decoded(R&& group) -> result<iterator> {
        return insert_group(end(), group, true);
    }

    /// Inserts a parameter before `pos`; returns the iterator to it.
    [[nodiscard]] auto insert(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator> {
        return original_param(key, value).and_then([this, pos](const detail::piece_list& param) -> result<iterator> {
            return insert_param(pos, param);
        });
    }

    /// Inserts the parameters of `group` before `pos`; returns the iterator to the first of them, or `pos` when the
    /// group is empty.
    [[nodiscard]] auto insert(iterator pos,
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<iterator> {
        return insert_group(pos, group, false);
    }

    template <detail::raw_param_group R> [[nodiscard]] auto insert(iterator pos, R&& group) -> result<iterator> {
        return insert_group(pos, group, false);
    }

    [[nodiscard]] auto insert_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator> {
        return insert_param(pos, encoded_param(key, value));
    }

    [[nodiscard]] auto insert_decoded(iterator pos,
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<iterator> {
        return insert_group(pos, group, true);
    }

    template <detail::param_group R> [[nodiscard]] auto insert_decoded(iterator pos, R&& group) -> result<iterator> {
        return insert_group(pos, group, true);
    }

    /// Replaces the parameter at `pos`, which is not end(); returns the iterator to it.
    [[nodiscard]] auto replace(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator> {
        return original_param(key, value).and_then([this, pos](const detail::piece_list& param) -> result<iterator> {
            return replace_params(pos, next(pos), param);
        });
    }

    /// Replaces the parameters [first, last) with those of `group`; returns the iterator to the first new parameter.
    /// An empty group erases them, as erase(first, last) does. When `first` is `last`, an empty group changes nothing
    /// and gives `last`, and another is inserted before `first`.
    [[nodiscard]] auto replace(iterator first, iterator last,
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<iterator> {
        return replace_group(first, last, group, false);
    }

    template <detail::raw_param_group R>
    [[nodiscard]] auto replace(iterator first, iterator last, R&& group) -> result<iterator> {
        return replace_group(first, last, group, false);
    }

    [[nodiscard]] auto replace_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator> {
        return replace_params(pos, next(pos), encoded_param(key, value));
    }

    [[nodiscard]] auto replace_decoded(iterator first, iterator last,
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<iterator> {
        return replace_group(first, last, group, true);
    }

    template <detail::param_group R>
    [[nodiscard]] auto replace_decoded(iterator first, iterator last, R&& group) -> result<iterator> {
        return replace_group(first, last, group, true);
    }

    /// Replaces every parameter with those of `group`; an empty group is clear().
    [[nodiscard]] auto assign(std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group)
        -> result<void> {
        return assign_group(group, false);
    }

    template <detail::raw_param_group R> [[nodiscard]] auto assign(R&& group) -> result<void> {
        return assign_group(group, false);
    }

    [[nodiscard]] auto assign_decoded(
        std::initializer_list<std::pair<std::string_view, std::optional<std::string_view>>> group) -> result<void> {
        return assign_group(group, true);
    }

    template <detail::param_group R> [[nodiscard]] auto assign_decoded(R&& group) -> result<void> {
        return assign_group(group, true);
    }

    /// Removes the '=' and the value of the parameter at `pos`, which is not end(), keeping its key text: "a=1"
    /// becomes "a". Returns the iterator to it; without a value, `pos`, and nothing changes. It never fails and never
    /// allocates.
    auto unset(iterator pos) noexcept -> iterator;

    /// Gives the parameter at `pos`, which is not end(), the value `value`, an original form, keeping its key text;
    /// an empty value still is one, so "a" becomes "a=". Returns the iterator to it. unset removes a value.
    [[nodiscard]] auto set(iterator pos, std::string_view value) -> result<iterator>;

    /// As set(pos, value), with `value` a decoded form.
    [[nodiscard]] auto set_decoded(iterator pos, std::string_view value) -> result<iterator> {
        return set_value(pos, encoded(value));
    }

    /// Erases the parameter at `pos`, which is not end(); returns the iterator to the parameter that followed it. It
    /// never fails and never allocates.
    auto erase(iterator pos) noexcept -> iterator { return erase(pos, next(pos)); }

    /// Erases the parameters [first, last); returns the iterator to the parameter that followed them, which is `last`
    /// when the range is empty. It never fails and never allocates.
    auto erase(iterator first, iterator last) noexcept -> iterator;

    /// Erases every parameter whose decoded key equals `key`, a decoded byte string, which may refer to the query;
    /// returns how many. It never fails and never allocates.
    auto erase(std::string_view key) noexcept -> std::size_t;

    /// With parameters whose decoded key equals `key`, gives the first the value `value`, an original form, keeps
    /// its key text, and erases the others; without, appends the parameter with `key` encoded. Returns the iterator
    /// to the parameter set.
    [[nodiscard]] auto set(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
        return original_value(value).and_then(
            [this, key](const std::optional<detail::piece>& v) -> result<iterator> { return set_param(key, v); });
    }

    /// As set, with `value` a decoded form.
    [[nodiscard]] auto set_decoded(std::string_view key, std::optional<std::string_view> value) -> result<iterator> {
        return set_param(key, encoded_value(value));
    }

    /// Removes the query, with its '?'.
    auto clear() noexcept -> void;

    ///@}

private:
    friend struct detail::access;

    params_ref(uri& owner, const query_rules& rules) noexcept : m_uri{&owner}, m_rules{rules} {}

    [[nodiscard]] auto current() const noexcept -> params_view;

    /// Precondition: `pos` is not end(), checked by assert.
    [[nodiscard]] auto next(iterator pos) const noexcept -> iterator;

    /// Where the parameter at `pos` starts in the query; the size of the query for end().
    [[nodiscard]] auto offset_of(iterator pos) const noexcept -> std::size_t;

    /// Whether `first` comes before `last`, which it must not follow, checked by assert.
    [[nodiscard]] auto precedes(iterator first, iterator last) const noexcept -> bool;

    /// The parameter that starts `offset` bytes into the query; end() when none does.
    [[nodiscard]] auto param_at(std::size_t offset) const noexcept -> iterator;

    [[nodiscard]] auto value_chars() const noexcept -> charset {
        return query_chars - (m_rules.semicolon_separator ? charset{"&;"} : charset{"&"});
    }

    [[nodiscard]] auto key_chars() const noexcept -> charset { return value_chars() - charset{"="}; }

    /// Static, as the pieces that refer to it need.
    [[nodiscard]] auto encode_chars() const noexcept -> const charset& {
        return m_rules.semicolon_separator ? detail::param_chars_without_semicolon : param_chars;
    }

    [[nodiscard]] auto encoded(std::string_view bytes) const noexcept -> detail::piece {
        return detail::piece::encoded(bytes, encode_chars(), m_rules.plus_as_space);
    }

    /// The key, and with a value '=' and the value.
    [[nodiscard]] static auto param_pieces(const detail::piece& key, const std::optional<detail::piece>& value) noexcept
        -> detail::piece_list {
        if (!value) {
            return {key};
        }
        return {key, detail::piece{"="}, *value};
    }

    [[nodiscard]] auto original_value(std::optional<std::string_view> value) const noexcept
        -> result<std::optional<detail::piece>>;

    [[nodiscard]] auto encoded_value(std::optional<std::string_view> value) const noexcept
        -> std::optional<detail::piece> {
        return value.transform([this](std::string_view v) -> detail::piece { return encoded(v); });
    }

    [[nodiscard]] auto original_param(std::string_view key, std::optional<std::string_view> value) const noexcept
        -> result<detail::piece_list>;

    [[nodiscard]] auto encoded_param(std::string_view key, std::optional<std::string_view> value) const noexcept
        -> detail::piece_list {
        return param_pieces(encoded(key), encoded_value(value));
    }

    /// Inserts the parameters that `params` writes, one or more, before `pos`.
    [[nodiscard]] auto insert_param(iterator pos, const detail::piece_list& params) -> result<iterator>;

    /// Replaces the parameters [first, last), of which there is at least one.
    [[nodiscard]] auto replace_params(iterator first, iterator last, const detail::piece_list& params)
        -> result<iterator>;

    /// Replaces what follows the key of the parameter at `pos` with '=' and `value`.
    [[nodiscard]] auto set_value(iterator pos, const detail::piece& value) -> result<iterator>;

    [[nodiscard]] auto set_param(std::string_view key, const std::optional<detail::piece>& value) -> result<iterator>;

    /// Gives edit(piece, count) the generated piece of `group` and the number of its elements; the error of its first
    /// invalid original form, when not `decoded`.
    template <class Group, class Edit>
    [[nodiscard]] auto with_group(Group& group, bool decoded, const Edit& edit) -> result<iterator>;

    template <class Group>
    [[nodiscard]] auto insert_group(iterator pos, Group& group, bool decoded) -> result<iterator>;

    template <class Group>
    [[nodiscard]] auto replace_group(iterator first, iterator last, Group& group, bool decoded) -> result<iterator>;

    template <class Group> [[nodiscard]] auto assign_group(Group& group, bool decoded) -> result<void>;

    /// Rewrites the query to `query`, removing it when there is none, and returns the parameter that starts `focus`
    /// bytes into it; end() for detail::no_position.
    [[nodiscard]] auto rewrite_at(const detail::piece_list* query, std::size_t focus) -> result<iterator>;

    uri* m_uri{};
    query_rules m_rules{};
};

} // namespace uripp

// The definitions are included at the end of uri.hpp, because of the circular dependency.
#include "uripp/uri.hpp"
