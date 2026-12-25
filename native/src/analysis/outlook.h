// Domain: trend-analysis
#pragma once
// 画面に出す「見通し」。最新の日の話題と予測、これまでの答え合わせ
#include "analysis/analysis_store.h"
#include "analysis/cause_store.h"

#include <lapilli/sqlite.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::analysis {

struct AmountOutlook {
    std::string source_id;
    double last = 0;
    std::optional<Direction> direction; // 3 日分の値が無ければ無い
    std::vector<RecordedForecast> forecasts;
};

struct TopicOutlook {
    RecordedTopic topic;
    std::map<int, RecordedForecast> stay; // 何日後か → 予測。出せないものは無い
    std::vector<AmountOutlook> amounts;
    std::optional<TopicCause> cause; // 広がりの小さい話題と、証拠の足りない話題には無い
};

struct Outlook {
    TrendDay day{};
    support::UtcTime observed_at{};
    std::vector<TopicOutlook> topics; // 広がりの大きい順
    std::string stay_shortage;        // 残る確率が 1 つも出せないときの理由
    Scores scores;                    // 前もって出した予測の答え合わせ
    Scores replay_scores;             // 過去の記録で試した分の答え合わせ
};

// まだ 1 日も記録が無ければ nullopt
[[nodiscard]] std::optional<Outlook> read_outlook(lapilli::sqlite::Database& analysis);

} // namespace tendentia::analysis
