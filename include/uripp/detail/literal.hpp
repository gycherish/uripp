#pragma once

#include "uripp/error.hpp"

namespace uripp::detail {

// A URI literal that does not parse calls the function named after its error. None of them is constexpr, so the call
// ends the constant evaluation, and compilers name the function in their diagnostics. They are never called at run
// time. The URI reference grammar gives only input_too_long, invalid_character, invalid_percent_encoding,
// invalid_ip_literal, invalid_port and colon_in_first_segment; the rest keep the dispatch a complete switch.

inline auto uri_literal_input_too_long() noexcept -> void {}
inline auto uri_literal_result_too_long() noexcept -> void {}
inline auto uri_literal_invalid_character() noexcept -> void {}
inline auto uri_literal_invalid_percent_encoding() noexcept -> void {}
inline auto uri_literal_missing_scheme() noexcept -> void {}
inline auto uri_literal_scheme_not_allowed() noexcept -> void {}
inline auto uri_literal_fragment_not_allowed() noexcept -> void {}
inline auto uri_literal_invalid_ip_literal() noexcept -> void {}
inline auto uri_literal_invalid_port() noexcept -> void {}
inline auto uri_literal_colon_in_first_segment() noexcept -> void {}
inline auto uri_literal_port_out_of_range() noexcept -> void {}
inline auto uri_literal_delimiter_in_decoded_host() noexcept -> void {}
inline auto uri_literal_too_many_params() noexcept -> void {}
inline auto uri_literal_base_not_uri() noexcept -> void {}
inline auto uri_literal_missing_leading_slash() noexcept -> void {}
inline auto uri_literal_no_space() noexcept -> void {}

constexpr auto uri_literal_failed(error e) noexcept -> void {
    switch (e) {
    case error::input_too_long:
        uri_literal_input_too_long();
        return;
    case error::result_too_long:
        uri_literal_result_too_long();
        return;
    case error::invalid_character:
        uri_literal_invalid_character();
        return;
    case error::invalid_percent_encoding:
        uri_literal_invalid_percent_encoding();
        return;
    case error::missing_scheme:
        uri_literal_missing_scheme();
        return;
    case error::scheme_not_allowed:
        uri_literal_scheme_not_allowed();
        return;
    case error::fragment_not_allowed:
        uri_literal_fragment_not_allowed();
        return;
    case error::invalid_ip_literal:
        uri_literal_invalid_ip_literal();
        return;
    case error::invalid_port:
        uri_literal_invalid_port();
        return;
    case error::colon_in_first_segment:
        uri_literal_colon_in_first_segment();
        return;
    case error::port_out_of_range:
        uri_literal_port_out_of_range();
        return;
    case error::delimiter_in_decoded_host:
        uri_literal_delimiter_in_decoded_host();
        return;
    case error::too_many_params:
        uri_literal_too_many_params();
        return;
    case error::base_not_uri:
        uri_literal_base_not_uri();
        return;
    case error::missing_leading_slash:
        uri_literal_missing_leading_slash();
        return;
    case error::no_space:
        uri_literal_no_space();
        return;
    }
}

} // namespace uripp::detail
