// Domain: trend-analysis
#pragma once
// 巡回の記録 (tendentia.db) から、ある日の一覧を読む。書き込みはしない
#include "analysis/topics.h"
#include "analysis/trend_day.h"
#include "support/utc_time.h"

#include <lapilli/sqlite.hpp>

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace tendentia::analysis {

struct DayList {
    support::UtcTime observed_at{};
    std::set<std::string> source_ids; // 24 時間以内に取れた取得元
    std::vector<ListedEntry> entries;
    WordSet common_words;
};

// 巡回の途中の一覧を読まないように、巡回が始まってからこれだけ待つ
inline constexpr std::chrono::minutes kCrawlSettles{30};

// その日の 7 時から後の、最初のまとまった巡回の時点の一覧。まだ無い、または途中なら nullopt
[[nodiscard]] std::optional<DayList> read_day_list(lapilli::sqlite::Database& trends, TrendDay day,
                                                   support::UtcTime now);
// 記録が残っている最初の日
[[nodiscard]] std::optional<TrendDay> first_recorded_day(lapilli::sqlite::Database& trends);

} // namespace tendentia::analysis
