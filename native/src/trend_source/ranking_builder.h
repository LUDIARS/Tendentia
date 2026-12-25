// Domain: trend-crawler
#pragma once
// JSON の応答から一覧を作るときの、共通の手順
#include "trend_source/ranking.h"

#include <portus/json.hpp>

namespace tendentia::trend_source {

inline constexpr std::size_t kMaxTitleUnits = 300;

// 文字列でなければ空。前後の空白は落とす
[[nodiscard]] std::string trimmed_text(const portus::Json& value);
[[nodiscard]] std::optional<std::string> none_if_empty(std::string text);
// 長さをそろえた題名で、次の順位の項目を足す
void add_item(Ranking& ranking, trend::RawItem item);

} // namespace tendentia::trend_source
