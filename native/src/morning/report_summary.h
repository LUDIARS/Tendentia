// Domain: trend-analysis
#pragma once
// 朝の報告をまとめて読み、推移と予測の集計を作る。決まった規則だけで数え、LLM は使わない
#include "morning/continuity.h"
#include "morning/daily_report.h"
#include "morning/evidence_sites.h"
#include "morning/next_day.h"
#include "morning/report_schedule.h"

#include <portus/json.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::morning {

struct DayTotals {
    std::string date;
    std::int64_t topics = 0;
    std::vector<std::string> missing_genres;
    std::int64_t continued = 0;
    std::optional<std::int64_t> voice_count;
    SourceCount sources;
    bool has_used_x = false; // 調べるのに X を使った
};

struct GenreRow {
    std::optional<std::int64_t> number; // 最新の報告での番号
    GenreHistory history;
};

struct RecurringName {
    std::string term;
    std::vector<std::string> days;
    std::vector<std::string> genres;
};

struct FixtureWord {
    std::string genre;
    std::string term;
    std::int64_t days = 0;
    bool is_generic = false; // どの分野にも出る語か、分野の名前そのもの
};

struct ReportSummary {
    // threads が指す。ReportSummary を動かしても場所が変わらないように、別に置く
    std::unique_ptr<const std::vector<TopicEntry>> entries;
    std::vector<std::string> report_dates;
    std::vector<std::string> missing_dates;
    std::vector<DayTotals> days;
    std::vector<GenreRow> genres;
    std::vector<GenreDay> cells;
    std::vector<TopicThread> threads;
    std::vector<RecurringName> recurring_names;
    std::vector<FixtureWord> fixtures;
    std::vector<ScheduledEvent> upcoming; // 最新の報告日からの予定
    std::vector<CheckedEvent> past_events;
    std::vector<ContinuationRate> rates;
    std::vector<TopicProspect> tomorrow;
    std::vector<WeeklyWord> weekly;
    std::vector<Publication> publications;

    [[nodiscard]] const std::string& latest_date() const { return report_dates.back(); }
};

// reports は 1 本以上で、日付の早い順
[[nodiscard]] ReportSummary summarize(const std::vector<DailyReport>& reports);
[[nodiscard]] portus::Json to_json(const ReportSummary& summary);

} // namespace tendentia::morning
