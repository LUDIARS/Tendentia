// Domain: trend-analysis
#pragma once
// これまでの続き方から、翌日も残る見込みと、毎週同じ曜日に出る語を求める
#include "morning/continuity.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

// 同じ日数だけ続いた話題が、過去に翌日も続いた回数
struct ContinuationRate {
    std::string bucket; // "1日目" "2日目" "3日以上"
    std::int64_t observed = 0;
    std::int64_t continued = 0;
    [[nodiscard]] double rate() const {
        return static_cast<double>(continued) / static_cast<double>(observed);
    }
};
// 翌日の報告が無い日は数えない。1 度も見ていない日数は入れない
[[nodiscard]] std::vector<ContinuationRate> continuation_rates(
    std::span<const GenreDay> cells, std::span<const std::string> report_dates);

struct TopicProspect {
    std::string genre;
    std::string topic;
    std::int64_t streak = 0;
    std::optional<ContinuationRate> basis; // 比べられる過去が無ければ無い
};
// 最新の報告の話題。長く続いているものから
[[nodiscard]] std::vector<TopicProspect> prospects(std::span<const GenreDay> cells,
                                                   std::span<const ContinuationRate> rates,
                                                   std::string_view latest_date);

struct GenreHistory {
    std::string genre;
    std::int64_t topic_days = 0;
    std::int64_t continued_days = 0;
    std::int64_t missing_days = 0;
    std::int64_t longest_streak = 0;
};
[[nodiscard]] std::vector<GenreHistory> genre_histories(std::span<const GenreDay> cells);

struct WeeklyWord {
    std::string genre;
    std::string term;
    std::string weekday; // "月"
    std::vector<std::string> seen_on;
    std::string next_date;
};
// 同じ分野で、同じ曜日にだけ 2 週以上出た語。次に出る見込みの日の順
[[nodiscard]] std::vector<WeeklyWord> weekly_words(std::span<const TopicEntry> entries,
                                                   std::string_view latest_date);

[[nodiscard]] std::string_view weekday_of(std::string_view date);

} // namespace tendentia::morning
