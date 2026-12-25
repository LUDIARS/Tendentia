// Domain: trend-crawler
#pragma once
// マップで開いた記録。サイト全体の分 (trend_clicks) と、ログインした人ごとの分 (user_clicks)
#include "support/utc_time.h"
#include "trend/interest.h"
#include "trend/interest_shape.h"

#include <lapilli/sqlite.hpp>

#include <chrono>
#include <cstdint>
#include <string_view>

namespace tendentia::trend_store {

// よく開くジャンルを学ぶのに使う期間。これより古い記録は、巡回のたびに消す
inline constexpr std::chrono::days kClickWindow{90};

void record_click(lapilli::sqlite::Database& database, const trend::ClickInput& click,
                  support::UtcTime at);
[[nodiscard]] trend::ClickStats click_stats(lapilli::sqlite::Database& database,
                                            support::UtcTime now);
std::int64_t prune_clicks_before(lapilli::sqlite::Database& database, std::string_view cutoff);

void record_user_click(lapilli::sqlite::Database& database, std::string_view user_id,
                       const trend::ClickInput& click, support::UtcTime at);
[[nodiscard]] trend::ClickStats user_click_stats(lapilli::sqlite::Database& database,
                                                 std::string_view user_id, support::UtcTime now);
std::int64_t prune_user_clicks_before(lapilli::sqlite::Database& database, std::string_view cutoff);

} // namespace tendentia::trend_store
