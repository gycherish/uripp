#include "uripp/percent_encoding.hpp"

#include <string>

inline auto decodes(std::string& s) -> bool { return uripp::decode(s, uripp::decode_options{}).has_value(); }
