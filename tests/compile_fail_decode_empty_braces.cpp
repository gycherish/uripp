// Empty braces after a non-const string: they could be the options of decode, or an empty text for the buffer form.

#include "uripp/percent_encoding.hpp"

#include <string>

inline auto decodes(std::string& s) -> bool { return uripp::decode(s, {}).has_value(); }
