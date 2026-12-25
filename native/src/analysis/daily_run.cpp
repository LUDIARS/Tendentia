// Domain: trend-analysis
#include "analysis/daily_run.h"

#include "analysis/cause_store.h"
#include "analysis/day_list.h"
#include "analysis/source_book.h"
#include "trend_store/settings.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace tendentia::analysis {
namespace {

using lapilli::sqlite::Database;
using std::chrono::days;

Momentum momentum_between(const Topic& before, const Topic& now) {
    if (now.site_count != before.site_count)
        return now.site_count > before.site_count ? Momentum::Up : Momentum::Down;
    if (now.best_rank != before.best_rank)
        return now.best_rank < before.best_rank ? Momentum::Up : Momentum::Down;
    return Momentum::Same;
}

// 前の記録とつないで、いつから出ているかと、動きを付ける
std::vector<RecordedTopic> compare_with_before(Database& analysis, TrendDay day,
                                               std::vector<Topic> topics) {
    constexpr days kLongestGap{2}; // 1 日取れなくても、続いていると見る
    const std::optional<TrendDay> before = day_before(analysis, day);
    const bool can_compare = before && day - *before <= kLongestGap;
    std::map<std::string, RecordedTopic> earlier;
    if (can_compare) {
        for (RecordedTopic& topic : topics_on(analysis, *before))
            earlier.emplace(topic.topic.key, std::move(topic));
    }
    std::vector<RecordedTopic> recorded;
    for (Topic& topic : topics) {
        RecordedTopic& added = recorded.emplace_back(
            RecordedTopic{.topic = std::move(topic),
                          .first_day = day,
                          .is_start_known = can_compare,
                          .momentum = can_compare ? Momentum::New : Momentum::Unknown});
        const auto found = earlier.find(added.topic.key);
        if (found == earlier.end()) continue;
        added.first_day = found->second.first_day;
        added.is_start_known = found->second.is_start_known;
        added.momentum = momentum_between(found->second.topic, added.topic);
    }
    return recorded;
}

// 出ていた取得元の半分以上が取れていなければ、消えたのか、取れなかっただけなのかが分からない
bool can_tell(const Topic& topic, const DayList& list) {
    const auto missing = std::ranges::count_if(
        topic.source_ids, [&](const std::string& id) { return !list.source_ids.contains(id); });
    return missing * 2 < std::ssize(topic.source_ids);
}

void follow_up(Database& analysis, TrendDay day, const DayList& list, const ListedDay& listed) {
    for (const int horizon : kHorizonDays) {
        std::vector<Followup> followups;
        for (const RecordedTopic& earlier : topics_on(analysis, day - days(horizon))) {
            const bool is_listed = listed.has_topic(TopicName(earlier.topic.key));
            const bool is_certain = is_listed || can_tell(earlier.topic, list);
            followups.push_back(
                {.topic_key = earlier.topic.key,
                 .is_listed = is_certain ? std::optional(is_listed) : std::nullopt});
        }
        record_followups(analysis, day - days(horizon), horizon, followups);
    }
}

void add_stay_forecasts(const StayHistory& history, const RecordedTopic& topic, TrendDay day,
                        std::vector<RecordedForecast>& forecasts) {
    for (const int horizon : kHorizonDays) {
        support::Expected<StayForecast> made = history.forecast(topic.segment_on(day), horizon);
        if (!made) continue;
        const StayForecast forecast = std::move(made).value();
        forecasts.push_back({.topic_key = topic.topic.key,
                             .subject = std::string(kStaySubject),
                             .horizon_days = horizon,
                             .value = forecast.probability,
                             .low = forecast.low,
                             .high = forecast.high,
                             .unchanged = 1,
                             .overall = forecast.overall,
                             .sample_count = forecast.sample_count,
                             .basis = forecast.basis,
                             .method = std::string(kStayMethod)});
    }
}

void add_amount_forecasts(const std::string& source_id, const AmountSeries& series, TrendDay day,
                          std::vector<RecordedForecast>& forecasts) {
    std::vector<std::vector<DayAmount>> all;
    for (const auto& [key, amounts] : series) all.push_back(amounts);
    const AmountErrors errors(all);
    for (const auto& [key, amounts] : series) {
        if (amounts.back().day != day.time_since_epoch().count()) continue; // 今日は出ていない
        for (const int horizon : kHorizonDays) {
            const support::Expected<AmountForecast> made = errors.forecast(amounts, horizon);
            if (!made) continue;
            forecasts.push_back({.topic_key = key,
                                 .subject = source_id,
                                 .horizon_days = horizon,
                                 .value = made->amount,
                                 .low = made->low,
                                 .high = made->high,
                                 .unchanged = made->last,
                                 .overall = std::nullopt,
                                 .sample_count = made->sample_count,
                                 .basis = "同じ取得元の過去の外れ方",
                                 .method = std::string(kAmountMethod)});
        }
    }
}

std::vector<RecordedForecast> forecast_day(Database& analysis, TrendDay day,
                                           const std::vector<RecordedTopic>& topics) {
    std::vector<RecordedForecast> forecasts;
    const StayHistory history = stay_history(analysis, day);
    for (const RecordedTopic& topic : topics) add_stay_forecasts(history, topic, day, forecasts);
    for (const auto& [source_id, series] : amount_series(analysis, day))
        add_amount_forecasts(source_id, series, day, forecasts);
    return forecasts;
}

struct DayInput {
    TrendDay day{};
    DayList list;
    const SourceBook& sources;
    std::vector<Mention> mentions; // きっかけを調べる日だけ
};

void run_day(Database& analysis, const DayInput& input, support::UtcTime now) {
    constexpr days kKeptDays{400};                // 去年の同じころと比べられるだけ残す
    constexpr std::chrono::hours kStillAhead{12}; // これより遅れて作った予測は「試し」に数える
    lapilli::sqlite::Transaction transaction(analysis);
    const TrendDay day = input.day;
    const DayList& list = input.list;
    const ListedDay listed(list.entries, input.sources.search_words());
    const std::vector<RecordedTopic> topics = compare_with_before(analysis, day, listed.topics());
    record_day(analysis, day, list.observed_at, topics);
    follow_up(analysis, day, list, listed);
    record_forecasts(analysis, {.day = day,
                                .made_at = now,
                                .is_replay = now - list.observed_at > kStillAhead,
                                .forecasts = forecast_day(analysis, day, topics)});
    if (!input.mentions.empty()) {
        record_causes(
            analysis, day,
            find_causes(analysis, topics, input.mentions, list.observed_at - kCauseWindow));
    }
    prune_days_before(analysis, day - kKeptDays);
    transaction.commit();
}

// 過去をたどる日には、きっかけまでは調べない (画面に出るのは最新の日だけ)
bool needs_causes(const DayList& list, support::UtcTime now) {
    return now - list.observed_at < std::chrono::hours(36);
}

SourceBook read_sources(Database& trends) {
    const support::Expected<trend::CrawlerConfig> config = trend_store::load_crawler_config(trends);
    if (!config) throw std::runtime_error(config.error().message);
    return SourceBook(*config);
}

} // namespace

int run_due_days(Database& trends, Database& analysis, support::UtcTime now,
                 const std::function<bool()>& should_stop) {
    const std::optional<TrendDay> last = last_day(analysis);
    const std::optional<TrendDay> first =
        last ? std::optional(*last + days(1)) : first_recorded_day(trends);
    if (!first) return 0;
    const SourceBook sources = read_sources(trends);
    int done = 0;
    for (TrendDay day = *first; day <= trend_day_of(now) && !should_stop(); day += days(1)) {
        std::optional<DayList> list = read_day_list(trends, sources, day, now);
        if (!list) continue; // 巡回の無かった日は抜ける
        std::vector<Mention> mentions;
        if (needs_causes(*list, now)) {
            mentions =
                read_mentions(trends, sources, list->observed_at - kCauseWindow, list->observed_at);
        }
        run_day(analysis,
                {.day = day,
                 .list = *std::move(list),
                 .sources = sources,
                 .mentions = std::move(mentions)},
                now);
        ++done;
    }
    return done;
}

} // namespace tendentia::analysis
