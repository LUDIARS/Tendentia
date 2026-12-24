// Domain: trend-crawler
#pragma once
// 一覧を組み立てる。ソースごとに最新の成功した取得と前回を比べ、ジャンルの順に束ねる
#include "trend/crawler_config.h"
#include "trend/types.h"

#include <lapilli/sqlite.hpp>

namespace tendentia::trend_store {

[[nodiscard]] trend::Overview build_overview(lapilli::sqlite::Database& database,
                                             const trend::CrawlerConfig& config);

} // namespace tendentia::trend_store
