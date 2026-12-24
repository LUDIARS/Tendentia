// Domain: trend-crawler
#pragma once
// 画面と、ほかのサービスに返す JSON。項目の名前と並びは Node 版と同じ
#include "trend/trend_map.h"
#include "trend/types.h"

#include <portus/json.hpp>

namespace tendentia::trend {

[[nodiscard]] portus::Json to_json(const Overview& overview);
[[nodiscard]] portus::Json to_json(const TrendMap& map);

} // namespace tendentia::trend
