// Domain: trend-crawler
#pragma once
// 巡回 1 回分。有効な取得元を順に取って履歴に残し、古い履歴と開いた記録を消す
//   1 つの取得元の失敗は、失敗として記録してほかを続ける (画面には前回に成功した分が出続ける)
#include "crawl/host_pacer.h"
#include "support/expected.h"
#include "support/utc_time.h"
#include "trend/crawler_config.h"
#include "trend_source/ranking.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::crawl {

struct SourceFailure {
    std::string source_id;
    std::string error;
};

struct CrawlResult {
    std::string crawled_at;
    int ok_count = 0;
    std::vector<SourceFailure> failed;
};
[[nodiscard]] portus::Json to_json(const CrawlResult& result);

using SourceFetcher = std::function<support::Expected<trend_source::Ranking>(
    const trend::Source& source, std::size_t limit, support::UtcTime now)>;

struct CrawlRequest {
    support::UtcTime now;
    std::optional<std::string> only_source_id; // あれば、その取得元だけ
};

// 設定が壊れているときと、待っている間に止められたときは失敗。止められるまでに取った分は残る
[[nodiscard]] support::Expected<CrawlResult> crawl_trends(lapilli::sqlite::Database& database,
                                                          const CrawlRequest& request,
                                                          const SourceFetcher& fetch,
                                                          HostPacer& pacer);

// 前回の巡回から決めた時間が経っていれば true。直前の試みから 30 分は空ける
[[nodiscard]] bool is_crawl_due(const trend::CrawlerConfig& config,
                                const std::optional<std::string>& last_crawled_at,
                                support::UtcTime now, support::UtcTime last_attempt);

} // namespace tendentia::crawl
