// Domain: trend-analysis
#include "x_sample/x_desk.h"

#include "x_sample/x_client.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <numeric>
#include <set>
#include <vector>

namespace tendentia::x_sample {
namespace {

using analysis::TopicOutlook;
using analysis::TrendDay;
using std::chrono::hours;

constexpr int kPageSize = 100;    // 1 回に取れる上限
constexpr int kSmallestPage = 10; // 1 回に取れる下限
constexpr int kWindows = 4;       // 話題の標本は、24 時間を 4 つに分けて取る
constexpr hours kWindow{6};

std::int64_t asked(const StepInputsView& input, RequestKind kind, std::string_view topic,
                   TrendDay from) {
    return std::ranges::count_if(input.requests, [&](const RequestRecord& request) {
        return request.kind == kind && request.subject == topic && request.day >= from;
    });
}

support::UtcTime this_hour(const StepInputsView& input) {
    constexpr std::chrono::minutes kSettled{1}; // 終わりの時刻が今に近すぎると断られる
    return std::chrono::floor<hours>(input.now - kSettled);
}

// 1 週間の、違う曜日と時刻から取る。29 時間ずつずらすと、同じ時刻に当たらない
std::optional<Step> usual_step(const StepInputsView& input) {
    constexpr std::chrono::days kWeek{7};
    constexpr hours kShift{29};
    constexpr hours kReach{160}; // さかのぼれるのは 7 日 (168 時間) まで
    const TrendDay today = analysis::trend_day_of(input.now);
    const std::int64_t pages =
        asked(input, RequestKind::UsualSample, "", today - kWeek + std::chrono::days(1));
    const std::int64_t left = input.settings.usual_per_week - pages * kPageSize;
    if (left < kSmallestPage) return std::nullopt;
    const support::UtcTime until = this_hour(input) - pages * kShift % kReach;
    return Step{.kind = RequestKind::UsualSample,
                .topic_key = {},
                .query = usual_query(),
                .span = {.from = until - hours(1), .until = until},
                .size = static_cast<int>(std::min<std::int64_t>(left, kPageSize))};
}

Step count_step(const StepInputsView& input, const TopicOutlook& topic) {
    const support::UtcTime until = this_hour(input);
    return {.kind = RequestKind::Count,
            .topic_key = topic.topic.topic.key,
            .query = topic_query(topic.topic.topic.title),
            .span = {.from = until - hours(48), .until = until},
            .size = 0};
}

bool is_moving(const TopicOutlook& topic) {
    return topic.topic.momentum == analysis::Momentum::New ||
           topic.topic.momentum == analysis::Momentum::Up;
}

// 前の日から見ていて、まだ年代を答えられない話題。決めた日数で見切る
bool needs_more(const StepInputsView& input, const TopicOutlook& topic) {
    std::set<TrendDay> days;
    for (const RequestRecord& request : input.requests)
        if (request.kind == RequestKind::TopicSample && request.subject == topic.topic.topic.key)
            days.insert(request.day);
    if (std::ssize(days) >= kFollowDays.count()) return false;
    const auto found = input.followed.find(topic.topic.topic.key);
    if (found == input.followed.end()) return false;
    const audience::AgeCounts& ages = found->second.ages;
    return std::accumulate(ages.begin(), ages.end(), std::int64_t{0}) < audience::kMinDeclared;
}

// 今日の標本を取る話題。もう始めたもの、続きの要るもの、動いているものの順に、広がりの大きいほうから
std::vector<const TopicOutlook*> chosen_topics(const StepInputsView& input) {
    std::vector<const TopicOutlook*> chosen;
    const auto add_if = [&](const auto& is_wanted) {
        for (const TopicOutlook& topic : input.outlook->topics) {
            if (std::ssize(chosen) >= input.settings.topics_per_day) return;
            if (is_wanted(topic) && !std::ranges::contains(chosen, &topic))
                chosen.push_back(&topic);
        }
    };
    add_if([&](const TopicOutlook& topic) {
        return asked(input, RequestKind::TopicSample, topic.topic.topic.key, input.outlook->day) >
               0;
    });
    add_if([&](const TopicOutlook& topic) { return needs_more(input, topic); });
    add_if(is_moving);
    return chosen;
}

std::optional<Step> topic_step(const StepInputsView& input) {
    const int size = std::max(input.settings.posts_per_topic / kWindows, kSmallestPage);
    for (const TopicOutlook* topic : chosen_topics(input)) {
        const std::string& key = topic->topic.topic.key;
        if (asked(input, RequestKind::Count, key, input.outlook->day) == 0)
            return count_step(input, *topic);
        const std::int64_t windows =
            asked(input, RequestKind::TopicSample, key, input.outlook->day);
        if (windows >= kWindows) continue;
        const support::UtcTime until = this_hour(input) - windows * kWindow;
        return Step{.kind = RequestKind::TopicSample,
                    .topic_key = key,
                    .query = topic_query(topic->topic.topic.title),
                    .span = {.from = until - kWindow, .until = until},
                    .size = size};
    }
    return std::nullopt;
}

std::optional<Step> other_count_step(const StepInputsView& input) {
    int rest = input.settings.counted_topics;
    for (const TopicOutlook& topic : input.outlook->topics) {
        if (rest-- <= 0) break;
        if (asked(input, RequestKind::Count, topic.topic.topic.key, input.outlook->day) == 0)
            return count_step(input, topic);
    }
    return std::nullopt;
}

// 取ってきて、記録する。使った額を返す
support::Expected<MicroDollars> take(lapilli::sqlite::Database& analysis, PostSource& source,
                                     const Step& step, TrendDay day) {
    if (step.kind == RequestKind::Count) {
        const auto counts = source.count_posts(step.query, step.span.until);
        if (!counts) return support::Unexpected(counts.error());
        record_counts(analysis, day, step.topic_key, *counts);
        return kCountPrice;
    }
    const auto posts = source.sample_posts(step.query, step.span, step.size);
    if (!posts) return support::Unexpected(posts.error());
    const std::chrono::year_month_day date(std::chrono::floor<std::chrono::days>(step.span.until));
    const Tally tally = tally_of(*posts, static_cast<int>(date.year()));
    add_tally(analysis, day, step.topic_key, tally);
    return tally.authors.posts * kPostPrice + tally.authors.authors * kProfilePrice;
}

} // namespace

MicroDollars Step::highest_cost() const {
    return kind == RequestKind::Count ? kCountPrice : size * (kPostPrice + kProfilePrice);
}

std::optional<Step> next_step(const StepInputsView& input) {
    if (!input.settings.is_enabled) return std::nullopt;
    if (std::optional<Step> step = usual_step(input)) return step;
    // 朝の解析が済むまでは、前の日の話題をもう一度取らないように待つ
    if (input.outlook == nullptr || input.outlook->day != analysis::trend_day_of(input.now))
        return std::nullopt;
    if (std::optional<Step> step = topic_step(input)) return step;
    return other_count_step(input);
}

bool is_stopped_on(std::span<const RequestRecord> requests, TrendDay day) {
    constexpr int kFailuresToStop = 3;
    int failures = 0;
    for (const RequestRecord& request : requests)
        if (request.day == day) failures = request.is_ok.value_or(false) ? 0 : failures + 1;
    return failures >= kFailuresToStop;
}

bool fits_cap(const XSettings& settings, MicroDollars spent, MicroDollars cost) {
    return settings.monthly_cap_dollars &&
           spent + cost <= *settings.monthly_cap_dollars * kOneDollar;
}

Progress work_once(lapilli::sqlite::Database& analysis, const analysis::Outlook* outlook,
                   PostSource& source, support::UtcTime now) {
    const XSettings settings = load_x_settings(analysis);
    const TrendDay today = analysis::trend_day_of(now);
    const std::vector<RequestRecord> requests = requests_since(analysis, today - kRequestMemory);
    if (is_stopped_on(requests, today)) return Progress::Idle;
    const std::map<std::string, Tally> followed =
        tallies_between(analysis, today - kFollowDays, today - std::chrono::days(1));
    const std::optional<Step> step = next_step({.settings = settings,
                                                .outlook = outlook,
                                                .requests = requests,
                                                .followed = followed,
                                                .now = now});
    if (!step || !fits_cap(settings, spent_in_month(analysis, now), step->highest_cost()))
        return Progress::Idle;
    const std::int64_t id = record_request(
        analysis,
        {.kind = step->kind, .subject = step->topic_key, .day = today, .is_ok = {}, .reason = {}},
        now, step->highest_cost());
    const support::Expected<MicroDollars> cost = take(analysis, source, *step, today);
    if (!cost) {
        fail_request(analysis, id, cost.error().message);
        return Progress::Failed;
    }
    settle_request(analysis, id, *cost);
    return Progress::Worked;
}

} // namespace tendentia::x_sample
