// Domain: trend-crawler
#pragma once
// ログインした人ごとの興味の設定と、開いた記録から見た本人の傾向。本人の分だけを扱う
#include "support/utc_time.h"
#include "trend/interest.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tendentia::trend_store {

struct GenreShare {
    std::string genre; // 今は無いジャンルの記録も数えるので、id のまま持つ
    std::int64_t count = 0;
    double share = 0;
};

struct WeeklyClicks {
    std::string week_start; // 月曜 (UTC) の日付
    std::int64_t total = 0;
    std::vector<std::pair<std::string, std::int64_t>> counts; // 多いジャンル 5 つだけ
};

struct OpenedTopic {
    std::string title;
    std::string genre;
    std::int64_t count = 0;
};

struct Tendency {
    std::int64_t total = 0;
    std::vector<GenreShare> genres;
    std::vector<WeeklyClicks> weekly; // 古い順に 8 週
    std::vector<OpenedTopic> topics;
    trend::InterestPrefs prefs;
};

// 未設定なら、サイトの既定
[[nodiscard]] trend::InterestPrefs load_user_prefs(lapilli::sqlite::Database& database,
                                                   std::string_view user_id);
trend::InterestPrefs save_user_prefs(lapilli::sqlite::Database& database, std::string_view user_id,
                                     const trend::InterestPrefs& prefs, support::UtcTime at);

[[nodiscard]] std::chrono::sys_days week_start_of(support::UtcTime time);
[[nodiscard]] Tendency user_tendency(lapilli::sqlite::Database& database, std::string_view user_id,
                                     support::UtcTime now);
[[nodiscard]] portus::Json to_json(const Tendency& tendency);

} // namespace tendentia::trend_store
