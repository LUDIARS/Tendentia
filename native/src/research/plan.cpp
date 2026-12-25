// Domain: trend-analysis
#include "research/plan.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

namespace tendentia::research {
namespace {

using analysis::Outlook;
using analysis::TopicOutlook;
using analysis::TrendDay;
using grok::Job;
using std::chrono::days;
using std::chrono::hours;
using std::chrono::minutes;
using support::UtcTime;

constexpr hours kJapanOffset{9};
constexpr int kFailuresToStop = 3;

UtcTime japan_moment(TrendDay date, minutes clock) { return UtcTime(date) + clock - kJapanOffset; }

struct Period {
    TrendDay date{};      // 受け持つ日
    bool is_open = false; // もう頼む時刻か
};

// いちばん新しい、頼む日。毎日の仕事は、過ぎた日の分をさかのぼらない
Period current_period(Job job, UtcTime now) {
    const TrendDay today = japan_date(now);
    const std::chrono::year_month_day date(today);
    switch (job) {
        case Job::Daily: return {today, now >= japan_moment(today, hours(7) + minutes(5))};
        case Job::AudienceDaily: return {today, now >= japan_moment(today, hours(7) + minutes(20))};
        case Job::Calendar: {
            const TrendDay monday = today - (std::chrono::weekday(today) - std::chrono::Monday);
            return {monday, now >= japan_moment(monday, hours(6) + minutes(30))};
        }
        case Job::ProfileWords:
        case Job::CauseSamples: {
            const TrendDay first(date.year() / date.month() / std::chrono::day(1));
            const minutes clock = hours(6) + (job == Job::CauseSamples ? minutes(30) : minutes(0));
            return {first, now >= japan_moment(first, clock)};
        }
        case Job::Context:
        case Job::Population:
        case Job::MissReview: break;
    }
    return {};
}

bool was_run_on(std::span<const RunRecord> runs, std::string_view job, std::string_view subject,
                TrendDay day) {
    return std::ranges::any_of(runs, [&](const RunRecord& run) {
        return run.job == job && run.subject == subject && run.finished_on == day;
    });
}

std::int64_t count_on(std::span<const RunRecord> runs, std::string_view job, TrendDay day) {
    return std::ranges::count_if(
        runs, [&](const RunRecord& run) { return run.job == job && run.finished_on == day; });
}

// 受け持つ日の分が済んだか、もう 3 回試したか、今日はもう試したか
bool is_period_over(const PlanView& input, Job job, TrendDay period) {
    constexpr std::int64_t kMaxTries = 3;
    const std::string subject = analysis::day_text(period);
    std::int64_t tries = 0;
    for (const RunRecord& run : input.runs) {
        if (run.job != grok::job_id(job) || run.subject != subject) continue;
        if (run.is_ok || run.finished_on == japan_date(input.now)) return true;
        ++tries;
    }
    return tries >= kMaxTries;
}

TimeWindow window_of(const PlanView& input, Job job, TrendDay period) {
    constexpr minutes kMorning = hours(7);
    const UtcTime morning = japan_moment(period, kMorning);
    switch (job) {
        case Job::Daily:
        case Job::AudienceDaily: return {morning - hours(24), morning};
        case Job::Calendar: return {morning, morning + days(14)};
        case Job::CauseSamples: {
            const bool is_first = std::ranges::none_of(input.runs, [&](const RunRecord& run) {
                return run.job == grok::job_id(job) && run.is_ok;
            });
            return {morning - (is_first ? days(90) : days(30)), morning};
        }
        case Job::ProfileWords:
        case Job::Context:
        case Job::Population:
        case Job::MissReview: break;
    }
    return {};
}

using Inputs = std::vector<std::pair<std::string, portus::Json>>;

Inputs time_inputs(const TimeWindow& window) {
    return {{"from", japan_iso_text(window.from)}, {"to", japan_iso_text(window.until)}};
}

PlannedJob scheduled_job(const PlanView& input, Job job, TrendDay period) {
    constexpr int kFirstSamples = 30;
    constexpr int kSamples = 10;
    constexpr hours kLongWindow{24 * 60};
    PlannedJob planned{.request = {.job = job,
                                   .subject = {},
                                   .date = analysis::day_text(japan_date(input.now)),
                                   .inputs = {}},
                       .record_subject = analysis::day_text(period),
                       .topic = {},
                       .window = window_of(input, job, period)};
    if (job != Job::ProfileWords) planned.request.inputs = time_inputs(planned.window);
    if (job == Job::CauseSamples) {
        const bool is_long = planned.window.until - planned.window.from > kLongWindow;
        planned.request.inputs.emplace_back("count", is_long ? kFirstSamples : kSamples);
    }
    return planned;
}

bool is_moving(const TopicOutlook& topic) {
    return topic.topic.momentum == analysis::Momentum::New ||
           topic.topic.momentum == analysis::Momentum::Up;
}

PlannedJob topic_job(const PlanView& input, Job job, const std::string& key,
                     const std::string& title, const TimeWindow& window) {
    PlannedJob planned{.request = {.job = job,
                                   .subject = key,
                                   .date = analysis::day_text(japan_date(input.now)),
                                   .inputs = {{"topic", grok::input_text(title)}}},
                       .record_subject = key,
                       .topic = title,
                       .window = window};
    for (auto& entry : time_inputs(window)) planned.request.inputs.push_back(std::move(entry));
    return planned;
}

bool can_run_more(const PlanView& input, Job job) {
    const int cap = input.settings.of(job).daily_cap;
    return input.settings.of(job).is_enabled &&
           count_on(input.runs, grok::job_id(job), japan_date(input.now)) < cap;
}

// 夜中から朝の解析までは、前の日の話題をもう一度調べないように待つ
bool has_todays_outlook(const PlanView& input) {
    return input.outlook != nullptr && input.outlook->day == japan_date(input.now);
}

// 手がかりのある、動いている話題を、広がりの大きい順に
std::optional<PlannedJob> next_context_job(const PlanView& input) {
    if (!has_todays_outlook(input) || !can_run_more(input, Job::Context)) return std::nullopt;
    for (const TopicOutlook& topic : input.outlook->topics) {
        const std::string& key = topic.topic.topic.key;
        if (!topic.cause || !is_moving(topic) ||
            was_run_on(input.runs, grok::job_id(Job::Context), key, japan_date(input.now)))
            continue;
        return topic_job(input, Job::Context, key, topic.topic.topic.title,
                         {topic.cause->cause.started_at - hours(24), input.outlook->observed_at});
    }
    return std::nullopt;
}

// 標本を取った話題だけ。母数の手がかりは、標本と合わせて使う
std::optional<PlannedJob> next_population_job(const PlanView& input) {
    if (!has_todays_outlook(input) || !can_run_more(input, Job::Population)) return std::nullopt;
    for (const TopicOutlook& topic : input.outlook->topics) {
        const analysis::Topic& facts = topic.topic.topic;
        if (!std::ranges::contains(input.sampled, facts.key) ||
            was_run_on(input.runs, grok::job_id(Job::Population), facts.key, japan_date(input.now)))
            continue;
        PlannedJob planned = topic_job(input, Job::Population, facts.key, facts.title, {});
        planned.request.inputs = {{"topic", grok::input_text(facts.title)},
                                  {"genre", std::string(trend::genre_label(facts.genre))}};
        return planned;
    }
    return std::nullopt;
}

std::optional<PlannedJob> next_miss_job(const PlanView& input) {
    if (!has_todays_outlook(input) || !can_run_more(input, Job::MissReview)) return std::nullopt;
    for (const Miss& miss : input.misses) {
        if (was_run_on(input.runs, grok::job_id(Job::MissReview), miss.topic_key,
                       japan_date(input.now)))
            continue;
        const UtcTime until = input.outlook->observed_at;
        PlannedJob planned = topic_job(input, Job::MissReview, miss.topic_key, miss.title,
                                       {until - days(miss.horizon_days), until});
        planned.request.inputs.emplace_back(
            "expected", std::format("{} 日後に一覧に残っている確率は {}%", miss.horizon_days,
                                    std::lround(miss.probability * 100)));
        planned.request.inputs.emplace_back(
            "actual", miss.is_listed ? "まだ一覧に残っていた" : "一覧から消えていた");
        return planned;
    }
    return std::nullopt;
}

} // namespace

TrendDay japan_date(UtcTime time) { return std::chrono::floor<days>(time + kJapanOffset); }

std::string japan_iso_text(UtcTime time) {
    constexpr std::size_t kToSeconds = 19; // "2026-12-25T07:00:00"
    return support::iso_text(time + kJapanOffset).substr(0, kToSeconds) + "+09:00";
}

bool is_stopped_today(std::span<const RunRecord> runs, bool is_writer, TrendDay today) {
    int failures = 0;
    for (const RunRecord& run : runs) {
        if (run.finished_on != today || (run.job == kWriterJob) != is_writer) continue;
        failures = run.is_ok ? 0 : failures + 1;
    }
    return failures >= kFailuresToStop;
}

std::optional<PlannedJob> next_job(const PlanView& input) {
    if (is_stopped_today(input.runs, false, japan_date(input.now))) return std::nullopt;
    for (const Job job : all_jobs()) {
        if (!is_scheduled(job) || !input.settings.of(job).is_enabled) continue;
        const Period period = current_period(job, input.now);
        if (period.is_open && !is_period_over(input, job, period.date))
            return scheduled_job(input, job, period.date);
    }
    if (std::optional<PlannedJob> planned = next_context_job(input)) return planned;
    if (std::optional<PlannedJob> planned = next_population_job(input)) return planned;
    return next_miss_job(input);
}

const TopicOutlook* next_topic_to_write(const PlanView& input) {
    const TrendDay today = japan_date(input.now);
    if (!has_todays_outlook(input) || !input.settings.is_writer_enabled ||
        is_stopped_today(input.runs, true, today) ||
        count_on(input.runs, kWriterJob, today) >= input.settings.writer_daily_cap)
        return nullptr;
    const bool waits_for_grok =
        can_run_more(input, Job::Context) && !is_stopped_today(input.runs, false, today);
    for (const TopicOutlook& topic : input.outlook->topics) {
        const std::string& key = topic.topic.topic.key;
        if (!topic.cause || !is_moving(topic) || was_run_on(input.runs, kWriterJob, key, today))
            continue;
        if (waits_for_grok && !was_run_on(input.runs, grok::job_id(Job::Context), key, today))
            continue;
        return &topic;
    }
    return nullptr;
}

} // namespace tendentia::research
