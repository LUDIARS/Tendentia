// Domain: trend-crawler
#pragma once
#include <portus/json.hpp>

#include <optional>
#include <string_view>

namespace tendentia::trend {

// JSON として読めなければ nullopt
[[nodiscard]] std::optional<portus::Json> parse_json(std::string_view text);

} // namespace tendentia::trend
