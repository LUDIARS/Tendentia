// Domain: trend-crawler
#include "trend/json_text.h"

namespace tendentia::trend {

std::optional<portus::Json> parse_json(std::string_view text) {
    try {
        return portus::Json::parse(text);
    } catch (const portus::JsonError&) {
        return std::nullopt;
    }
}

} // namespace tendentia::trend
