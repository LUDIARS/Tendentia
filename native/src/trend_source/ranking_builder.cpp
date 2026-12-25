// Domain: trend-crawler
#include "trend_source/ranking_builder.h"

#include <portus/text.hpp>
#include <portus/web/text/text.hpp>

#include <utility>

namespace tendentia::trend_source {

std::string trimmed_text(const portus::Json& value) {
    return std::string(portus::ecma_trim(value.as_string()));
}

std::optional<std::string> none_if_empty(std::string text) {
    return text.empty() ? std::nullopt : std::optional(std::move(text));
}

void add_item(Ranking& ranking, trend::RawItem item) {
    item.rank = std::ssize(ranking) + 1;
    item.title = portus::web::js::slice_units(item.title, kMaxTitleUnits);
    ranking.push_back(std::move(item));
}

} // namespace tendentia::trend_source
