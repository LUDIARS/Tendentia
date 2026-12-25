// Domain: trend-analysis
#include "research/research_settings.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace tendentia::research {
namespace {

using grok::Job;
using portus::Json;

struct JobFactsView {
    Job job;
    std::string_view label;
    bool is_scheduled;
    int default_cap;
};
constexpr std::array<JobFactsView, kJobCount> kJobs{{
    {Job::Daily, "24 分野の朝の話題 (毎日 7:05)", true, 1},
    {Job::AudienceDaily, "層ごとの話題 (毎日 7:20)", true, 1},
    {Job::Calendar, "先 2 週間の予定 (月曜 6:30)", true, 1},
    {Job::ProfileWords, "名乗り方の言葉 (毎月 1 日 6:00)", true, 1},
    {Job::CauseSamples, "理由の見本 (毎月 1 日 6:30)", true, 1},
    {Job::Context, "話題の理由と背景", false, 10},
    {Job::Population, "層と母数の手がかり", false, 2},
    {Job::MissReview, "外れた予測の調べ直し", false, 3},
}};

constexpr int kMaxCap = 50;

const JobFactsView& facts_of(Job job) { return *std::ranges::find(kJobs, job, &JobFactsView::job); }

std::optional<int> read_cap(const Json& written) {
    const double cap = written.as_number();
    if (!written.is_number() || std::trunc(cap) != cap || cap < 1 || cap > kMaxCap)
        return std::nullopt;
    return static_cast<int>(cap);
}

} // namespace

std::span<const Job> all_jobs() {
    static constexpr std::array<Job, kJobCount> kAll = [] {
        std::array<Job, kJobCount> all{};
        std::ranges::transform(kJobs, all.begin(), &JobFactsView::job);
        return all;
    }();
    return kAll;
}

std::string_view job_label(Job job) { return facts_of(job).label; }
bool is_scheduled(Job job) { return facts_of(job).is_scheduled; }

std::optional<Job> job_from_id(std::string_view id) {
    const auto jobs = all_jobs();
    const auto found = std::ranges::find(jobs, id, grok::job_id);
    return found == jobs.end() ? std::nullopt : std::optional(*found);
}

const JobSetting& ResearchSettings::of(Job job) const {
    return jobs.at(static_cast<std::size_t>(job));
}

bool ResearchSettings::has_enabled_job() const {
    return std::ranges::any_of(jobs, &JobSetting::is_enabled);
}

ResearchSettings default_settings() {
    ResearchSettings settings;
    for (const JobFactsView& facts : kJobs)
        settings.jobs.at(static_cast<std::size_t>(facts.job)).daily_cap = facts.default_cap;
    return settings;
}

support::Expected<ResearchSettings> read_settings(const Json& written) {
    ResearchSettings settings = default_settings();
    const Json& jobs = written.at("jobs");
    if (!jobs.is_object() || !written.at("writer").is_object())
        return support::failure("設定の形が正しくありません");
    for (const Job job : all_jobs()) {
        const Json& one = jobs.at(grok::job_id(job));
        const std::string label(job_label(job));
        if (!one.at("enabled").is_bool()) return support::failure(label + ": 入切がありません");
        JobSetting& setting = settings.jobs.at(static_cast<std::size_t>(job));
        setting.is_enabled = one.at("enabled").as_bool();
        if (is_scheduled(job)) continue;
        const std::optional<int> cap = read_cap(one.at("dailyCap"));
        if (!cap) return support::failure(label + ": 1 日の上限は 1〜50 の整数で入力してください");
        setting.daily_cap = *cap;
    }
    const Json& writer = written.at("writer");
    const std::optional<int> cap = read_cap(writer.at("dailyCap"));
    if (!writer.at("enabled").is_bool() || !cap)
        return support::failure("理由の文: 1 日の上限は 1〜50 の整数で入力してください");
    settings.is_writer_enabled = writer.at("enabled").as_bool();
    settings.writer_daily_cap = *cap;
    return settings;
}

Json to_json(const ResearchSettings& settings) {
    Json jobs = Json::object({});
    for (const Job job : all_jobs()) {
        jobs.set(std::string(grok::job_id(job)),
                 Json::object({{"enabled", settings.of(job).is_enabled},
                               {"dailyCap", settings.of(job).daily_cap}}));
    }
    return Json::object({{"jobs", std::move(jobs)},
                         {"writer", Json::object({{"enabled", settings.is_writer_enabled},
                                                  {"dailyCap", settings.writer_daily_cap}})}});
}

} // namespace tendentia::research
