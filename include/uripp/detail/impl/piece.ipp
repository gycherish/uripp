#pragma once

#include "uripp/detail/piece.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <expected>
#include <optional>
#include <string_view>
#include <type_traits>

namespace uripp::detail {

constexpr auto scan_encoded(
    std::string_view bytes, const charset& allowed, bool space_as_plus, path_head_scanner& scanner) noexcept -> void {
    for (std::size_t i = 0; i < bytes.size() && !scanner.done(); ++i) {
        std::array<char, 3> written{};
        const char* const end =
            encode_into(written.data(), std::string_view{bytes.data() + i, 1}, allowed, space_as_plus);
        scanner.add(std::string_view{written.data(), end});
    }
}

constexpr auto piece::encoded(std::string_view bytes, const charset& allowed, bool space_as_plus) noexcept -> piece {
    piece p{bytes};
    p.m_length = encoded_length(bytes, allowed, space_as_plus);
    p.m_allowed = allowed;
    p.m_encoded = true;
    p.m_space_as_plus = space_as_plus;
    return p;
}

constexpr auto piece::generated(const piece_generator& generator, std::size_t length, bool independent) noexcept
    -> piece {
    piece p;
    p.m_generator = &generator;
    p.m_length = length;
    p.m_independent = independent;
    return p;
}

inline auto piece::independent_of(std::string_view text) const noexcept -> bool {
    if (m_generator) {
        return m_independent;
    }
    return !overlaps(m_source, text);
}

inline auto piece::write(char* out) const noexcept -> char* {
    if (m_generator) {
        m_generator->write(out, m_length);
        return out + m_length;
    }
    if (m_encoded) {
        return encode_into(out, m_source, m_allowed, m_space_as_plus);
    }
    if (!m_source.empty()) {
        std::memcpy(out, m_source.data(), m_source.size());
    }
    return out + m_source.size();
}

constexpr auto piece::scan(path_head_scanner& scanner) const noexcept -> void {
    if (m_generator) {
        m_generator->scan(scanner);
    } else if (m_encoded) {
        scan_encoded(m_source, m_allowed, m_space_as_plus, scanner);
    } else {
        scanner.add(m_source);
    }
}

constexpr auto piece_list::push_back(const piece& p) noexcept -> void {
    assert(m_count < capacity);
    if (m_count < capacity) {
        m_items[m_count++] = p;
    }
}

constexpr auto piece_list::length() const noexcept -> std::size_t {
    std::size_t total = 0;
    for (const piece& p : *this) {
        total = saturating_add(total, p.length());
    }
    return total;
}

constexpr auto piece_list::head() const noexcept -> path_head {
    path_head_scanner scanner;
    for (const piece& p : *this) {
        if (scanner.done()) {
            break;
        }
        p.scan(scanner);
    }
    return scanner.head();
}

inline auto piece_list::write(char* out) const noexcept -> char* {
    for (const piece& p : *this) {
        out = p.write(out);
    }
    return out;
}

template <class T>
requires is_text_element<T>
constexpr auto element_text(const T& element) noexcept -> std::string_view {
    if constexpr (std::is_pointer_v<T>) {
        assert(element);
        if (!element) {
            return {};
        }
        // Not std::string_view(const char*), which the standard does not declare noexcept.
        std::size_t size = 0;
        while (element[size] != '\0') {
            ++size;
        }
        return std::string_view{element, size};
    } else {
        // A copy, or the conversion of std::basic_string, both noexcept.
        return std::string_view{element};
    }
}

template <class Element, class Visit>
constexpr auto visit_element(const Element& element, const Visit& visit) noexcept -> bool {
    if constexpr (is_text_element<Element>) {
        return visit(element_text(element), group_run::segment);
    } else if constexpr (std::is_same_v<Element, param_view>) {
        if (!visit(element.key(), group_run::key)) {
            return false;
        }
        return !element.has_value() ||
            (visit(key_value_separator, group_run::separator) && visit(element.value(), group_run::value));
    } else {
        if (!visit(element_text(element.first), group_run::key)) {
            return false;
        }
        using value_type = std::remove_const_t<typename Element::second_type>;
        if constexpr (is_text_element<value_type>) {
            return visit(key_value_separator, group_run::separator) &&
                visit(element_text(element.second), group_run::value);
        } else {
            // has_value() and the const operator* are noexcept; value() would throw.
            return !element.second.has_value() ||
                (visit(key_value_separator, group_run::separator) &&
                    visit(element_text(*element.second), group_run::value));
        }
    }
}

template <class Element>
template <class Visit>
constexpr auto group_generator<Element>::visit_runs(const Visit& visit) const noexcept -> void {
    const std::string_view separator = is_text_element<Element> ? segment_separator : param_separator;
    for (std::size_t i = 0; i < m_count; ++i) {
        if (i > 0 && !visit(separator, group_run::separator)) {
            return;
        }
        if (!visit_element(m_first[i], visit)) {
            return;
        }
    }
}

template <class Element>
template <class Check>
auto group_generator<Element>::measure(std::string_view text, const Check& check) const noexcept
    -> result<group_measure> {
    group_measure measured{.length = 0, .independent = true};
    std::optional<error> failed;
    visit_runs([&](std::string_view bytes, group_run kind) -> bool {
        if (kind != group_run::separator) {
            if (const result<void> valid = check(bytes, kind); !valid) {
                failed = valid.error();
                return false;
            }
            // The second pass reads a pointer again up to its NUL, which may be the one after `text`, and a text
            // growing in place overwrites that NUL before then.
            const bool reads_text_end =
                reads_terminator<Element> && bytes.data() + bytes.size() == text.data() + text.size();
            measured.independent = measured.independent && !overlaps(bytes, text) && !reads_text_end;
        }
        measured.length = saturating_add(measured.length, written_length(bytes, kind));
        return true;
    });
    if (failed) {
        return std::unexpected{*failed};
    }
    return measured;
}

template <class Element> auto group_generator<Element>::write(char* out, std::size_t length) const noexcept -> void {
    std::size_t left = length;
    visit_runs([&](std::string_view bytes, group_run kind) -> bool {
        const std::size_t size = written_length(bytes, kind);
        if (size > left) {
            return false;
        }
        if (encodes(kind)) {
            out = encode_into(out, bytes, m_allowed, m_space_as_plus);
        } else if (!bytes.empty()) {
            std::memcpy(out, bytes.data(), bytes.size());
            out += bytes.size();
        }
        left -= size;
        return true;
    });
    for (; left > 0; --left) {
        *out++ = ' ';
    }
}

template <class Element> auto group_generator<Element>::scan(path_head_scanner& scanner) const noexcept -> void {
    visit_runs([&](std::string_view bytes, group_run kind) -> bool {
        if (encodes(kind)) {
            scan_encoded(bytes, m_allowed, m_space_as_plus, scanner);
        } else {
            scanner.add(bytes);
        }
        return !scanner.done();
    });
}

} // namespace uripp::detail
