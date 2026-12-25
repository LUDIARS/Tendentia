// Domain: trend-analysis
#pragma once
// 解析の記録。巡回の DB とは別のファイルに置くので、Node 版の表も、AWS への写しも変わらない
//   話題と予測の行は、あとから書き換えられない (DB
//   の引き金で断る)。答え合わせは、別の行と突き合わせる
//   個人の情報は入らない。入るのは、話題の名前、取得元、集計した数だけ
#include "analysis/amount.h"
#include "analysis/stay.h"
#include "analysis/topics.h"
#include "analysis/trend_day.h"
#include "support/utc_time.h"

#include <lapilli/sqlite.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::analysis {

inline constexpr std::string_view kAnalysisFile = "analysis.db";
// 予測の対象。値の予測では、取得元の id がここに入る
inline constexpr std::string_view kStaySubject = "stay";
inline constexpr std::string_view kStayMethod = "stay-1"; // 式を変えたら番号を上げる
inline constexpr std::string_view kAmountMethod = "amount-1";

// (無ければ作って) 開き、表をそろえる
[[nodiscard]] lapilli::sqlite::Database open_analysis_database(
    const std::filesystem::path& data_dir);

struct RecordedTopic {
    Topic topic;
    TrendDay first_day{};        // 続けて出ている間の、最初の日
    bool is_start_known = false; // 記録の始まりより後に出てきたか
    Momentum momentum = Momentum::Unknown;

    [[nodiscard]] Segment segment_on(TrendDay day) const;
};

// 出ている媒体の多い順、広がっている順、順位の順
[[nodiscard]] bool is_wider(const RecordedTopic& a, const RecordedTopic& b);

struct RecordedForecast {
    std::string topic_key;
    std::string subject;
    int horizon_days = 0;
    double value = 0;
    double low = 0;
    double high = 0;
    double unchanged = 0;          // 「今のまま」と言うだけの予測
    std::optional<double> overall; // 全部の話題の割合。残るかどうかの予測だけ
    std::int64_t sample_count = 0;
    std::string basis;
    std::string method;
};

[[nodiscard]] std::optional<TrendDay> last_day(lapilli::sqlite::Database& analysis);
// day より前で、いちばん近い記録
[[nodiscard]] std::optional<TrendDay> day_before(lapilli::sqlite::Database& analysis, TrendDay day);

[[nodiscard]] support::UtcTime observed_at(lapilli::sqlite::Database& analysis, TrendDay day);

void record_day(lapilli::sqlite::Database& analysis, TrendDay day, support::UtcTime observed_at,
                std::span<const RecordedTopic> topics);
[[nodiscard]] std::vector<RecordedTopic> topics_on(lapilli::sqlite::Database& analysis,
                                                   TrendDay day);

// 古い日の記録を、答え合わせごと消す
void prune_days_before(lapilli::sqlite::Database& analysis, TrendDay day);

struct Followup {
    std::string topic_key;
    std::optional<bool> is_listed; // 取得元が取れていなくて、確かめられなければ無い
};
void record_followups(lapilli::sqlite::Database& analysis, TrendDay day, int horizon_days,
                      std::span<const Followup> followups);

// day までに答えの出た分だけを数える
[[nodiscard]] StayHistory stay_history(lapilli::sqlite::Database& analysis, TrendDay day);

using AmountSeries = std::map<std::string, std::vector<DayAmount>, std::less<>>; // 話題ごと
// 取得元ごとの、直近 90 日の値
[[nodiscard]] std::map<std::string, AmountSeries> amount_series(lapilli::sqlite::Database& analysis,
                                                                TrendDay day);

struct ForecastBatch {
    TrendDay day{};
    support::UtcTime made_at{};
    bool is_replay = false; // 過去の日の分を、その日までの記録だけで後から試したもの
    std::vector<RecordedForecast> forecasts;
};
void record_forecasts(lapilli::sqlite::Database& analysis, const ForecastBatch& batch);
[[nodiscard]] std::vector<RecordedForecast> forecasts_on(lapilli::sqlite::Database& analysis,
                                                         TrendDay day);

// 答え合わせ。小さいほど良い。「今のまま」と「全体の割合」は、何も考えずに言える予測
struct StayScore {
    int horizon_days = 0;
    std::int64_t count = 0;
    double brier = 0;
    double unchanged_brier = 0;
    double overall_brier = 0;
    [[nodiscard]] bool is_useful() const {
        return brier < unchanged_brier && brier < overall_brier;
    }
};
struct AmountScore {
    int horizon_days = 0;
    std::int64_t count = 0;
    double in_range = 0;        // 幅に入った割合。目標は 90%
    double error = 0;           // 外れた大きさ (対数の差) の平均
    double unchanged_error = 0; // 「今のまま」の外れ
    [[nodiscard]] bool is_useful() const { return error < unchanged_error; }
};
struct Scores {
    std::vector<StayScore> stay;
    std::vector<AmountScore> amount;
};
// 今の式の、直近 90 日の分
[[nodiscard]] Scores scores_on(lapilli::sqlite::Database& analysis, TrendDay day, bool is_replay);

} // namespace tendentia::analysis
