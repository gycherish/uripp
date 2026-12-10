#pragma once

#include "uripp/charset.hpp"
#include "uripp/detail/access.hpp"
#include "uripp/detail/assemble.hpp"
#include "uripp/error.hpp"
#include "uripp/params_view.hpp"
#include "uripp/types.hpp"

#include <cstddef>
#include <optional>
#include <string_view>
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
/// empty parameter leaves none, as an empty query has no parameters: it returns end(). Erasing the last parameter
/// removes the query with its '?'; any other edit that leaves the query empty keeps the '?'.
class params_ref {
public:
    using iterator = params_view::iterator;

    [[nodiscard]] auto begin() const noexcept -> iterator;
    [[nodiscard]] auto end() const noexcept -> iterator;
    /// Whether there are no parameters: the query is missing or empty.
    [[nodiscard]] auto empty() const noexcept -> bool;
    /// The number of parameters, counted anew on each call.
    [[nodiscard]] auto size() const noexcept -> std::size_t;
    /// Parameter `i`, found by a linear scan. Precondition: i < size(), checked by assert.
    [[nodiscard]] auto operator[](std::size_t i) const noexcept -> param_view;
    /// The first parameter whose decoded key equals `key`, a decoded byte string; end() when there is none.
    [[nodiscard]] auto find(std::string_view key) const noexcept -> iterator;
    /// A lazy forward range of the parameters whose decoded key equals `key`, valid until the value changes.
    [[nodiscard]] auto find_all(std::string_view key) const;
    [[nodiscard]] auto contains(std::string_view key) const noexcept -> bool;
    /// All the parameters, as params_view::to_vector gives them.
    [[nodiscard]] auto to_vector() const -> result<std::vector<param_view>>;

    // Each `pos` must be an iterator of the query as it is now, end() included, checked by assert. An original key
    // must be query characters and valid "%XX" without a separator or '='; an original value, without a separator;
    // otherwise invalid_character or invalid_percent_encoding. A decoded key or value is encoded with param_chars,
    // without ';' too when it separates, and a space is written '+' with plus_as_space. On failure the value is
    // unchanged.

    /// Appends a parameter; returns the iterator to it.
    [[nodiscard]] auto append(std::string_view key, std::optional<std::string_view> value) -> result<iterator>;
    [[nodiscard]] auto append_decoded(std::string_view key, std::optional<std::string_view> value) -> result<iterator>;
    /// Inserts a parameter before `pos`; returns the iterator to it.
    [[nodiscard]] auto insert(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator>;
    [[nodiscard]] auto insert_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator>;
    /// Replaces the parameter at `pos`, which is not end(); returns the iterator to it.
    [[nodiscard]] auto replace(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator>;
    [[nodiscard]] auto replace_decoded(iterator pos, std::string_view key, std::optional<std::string_view> value)
        -> result<iterator>;
    /// Erases the parameter at `pos`, which is not end(); returns the iterator to the parameter that followed it. It
    /// never fails and never allocates.
    auto erase(iterator pos) noexcept -> iterator;
    /// Erases every parameter whose decoded key equals `key`, a decoded byte string, which may refer to the query;
    /// returns how many. It never fails and never allocates.
    auto erase(std::string_view key) noexcept -> std::size_t;
    /// With parameters whose decoded key equals `key`, gives the first the value `value`, an original form, keeps
    /// its key text, and erases the others; without, appends the parameter with `key` encoded. Returns the iterator
    /// to the parameter set.
    [[nodiscard]] auto set(std::string_view key, std::optional<std::string_view> value) -> result<iterator>;
    /// As set, with `value` a decoded form.
    [[nodiscard]] auto set_decoded(std::string_view key, std::optional<std::string_view> value) -> result<iterator>;
    /// Removes the query, with its '?'.
    auto clear() noexcept -> void;

private:
    friend struct detail::access;

    params_ref(uri& owner, const query_rules& rules) noexcept : m_uri{&owner}, m_rules{rules} {}

    [[nodiscard]] auto current() const noexcept -> params_view;
    /// Where the parameter at `pos` starts in the query.
    [[nodiscard]] auto offset_of(iterator pos) const noexcept -> std::size_t;
    /// The parameter that starts `offset` bytes into the query; end() when none does.
    [[nodiscard]] auto param_at(std::size_t offset) const noexcept -> iterator;
    [[nodiscard]] auto separators() const noexcept -> charset;
    [[nodiscard]] auto encoded(std::string_view bytes) const noexcept -> detail::piece;
    [[nodiscard]] auto validate(std::string_view key, std::optional<std::string_view> value) const noexcept
        -> result<void>;
    /// The pieces of a parameter: the key, and with a value '=' and the value.
    [[nodiscard]] static auto param(const detail::piece& key, const std::optional<detail::piece>& value) noexcept
        -> detail::pieces;
    [[nodiscard]] auto insert_param(iterator pos, const detail::pieces& param) -> result<iterator>;
    [[nodiscard]] auto replace_param(iterator pos, const detail::pieces& param) -> result<iterator>;
    [[nodiscard]] auto set_param(std::string_view key, const std::optional<detail::piece>& value) -> result<iterator>;
    /// Rewrites the query to `query`, removing it when there is none, and returns the parameter that starts `focus`
    /// bytes into it; end() for detail::no_position.
    [[nodiscard]] auto rewrite(const detail::pieces* query, std::size_t focus) -> result<iterator>;

    uri* m_uri;
    query_rules m_rules;
};

} // namespace uripp

// The members that use uri are defined there, after it.
#include "uripp/uri.hpp"
