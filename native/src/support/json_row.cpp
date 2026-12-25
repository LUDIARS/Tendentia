// Domain: native-foundation
#include "support/json_row.h"

#include <portus/text.hpp>

#include <cmath>

namespace tendentia::support {
namespace {

constexpr double kMaxSafeInteger = 9'007'199'254'740'991;

} // namespace

std::int64_t JsonRowReader::integer(const char* name, std::int64_t min) {
    const portus::Json& value = row_.at(name);
    const double number = value.is_number() ? value.as_number() : kMaxSafeInteger * 2;
    if (!require(number >= static_cast<double>(min) && number <= kMaxSafeInteger &&
                 std::trunc(number) == number))
        return 0;
    return static_cast<std::int64_t>(number);
}

std::string JsonRowReader::text(const char* name, std::size_t max_length) {
    const portus::Json& value = row_.at(name);
    if (!require(value.is_string() && portus::utf16_length(value.as_string()) <= max_length))
        return {};
    return value.as_string();
}

std::optional<std::string> JsonRowReader::nullable_text(const char* name, std::size_t max_length) {
    const portus::Json* const value = row_.find(name);
    if (value != nullptr && value->is_null()) return std::nullopt;
    return text(name, max_length);
}

bool JsonRowReader::require(bool condition) {
    is_valid_ = is_valid_ && condition;
    return condition;
}

} // namespace tendentia::support
