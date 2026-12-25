// Domain: trend-analysis
#include "research/desk.h"

#include "research/answer_check.h"
#include "x_sample/x_store.h"

#include <portus/json.hpp>

#include <string>
#include <utility>
#include <vector>

namespace tendentia::research {
namespace {

using grok::Job;
using lapilli::sqlite::Database;
using portus::Json;

bool is_stopping(const DeskTools& tools) {
    return !tools.environment.wait(std::chrono::milliseconds(0));
}

std::vector<std::string> words_to_find(const PlannedJob& planned, const Json& row) {
    switch (planned.request.job) {
        case Job::Context:
        case Job::MissReview: return {planned.topic};
        case Job::Population: return {row.at("value").as_string()};
        case Job::Calendar: {
            std::vector<std::string> words{row.at("title").as_string()};
            for (const Json& word : row.at("keywords").items()) words.push_back(word.as_string());
            return words;
        }
        case Job::Daily:
        case Job::AudienceDaily:
        case Job::ProfileWords:
        case Job::CauseSamples: break;
    }
    return {row.at("topic").as_string()};
}

// 期間の中の出来事だと言っている行だけ、ページの日時も確かめる
bool needs_time(Job job, const Json& row) {
    return job == Job::Daily || job == Job::MissReview ||
           (job == Job::Context && row.at("kind").as_string() != "background");
}

// ページで確かめた行を、URL の代わりに媒体名を付けて返す。確かめられなければ nullopt
std::optional<Json> proven_row(const PlannedJob& planned, Json row, const PageReader& read_page) {
    if (!row.at("url").is_string()) {
        // X で見たという行。自分で測った X の件数と突き合わせられるまでは、理由の材料にしない
        return planned.request.job == Job::Context ? std::nullopt : std::optional(std::move(row));
    }
    constexpr std::chrono::hours kSlack{24}; // 記事が、出来事の少し前や後に出ることがある
    PageClaim claim{.url = row.at("url").as_string(),
                    .any_words = words_to_find(planned, row),
                    .value = std::nullopt,
                    .window = std::nullopt};
    if (planned.request.job == Job::Population) claim.value = row.at("value").as_string();
    if (needs_time(planned.request.job, row))
        claim.window = TimeWindow{planned.window.from - kSlack, planned.window.until + kSlack};
    const support::Expected<PageProof> proof = prove_page(claim, read_page);
    if (!proof) return std::nullopt;
    Json proven = Json::object({});
    for (const auto& [name, value] : row.members())
        if (name != "url") proven.set(name, value);
    proven.set("site", proof->site);
    return proven;
}

RunRecord failed_run(std::string job, std::string subject, support::UtcTime now,
                     std::string reason) {
    return {.job = std::move(job),
            .subject = std::move(subject),
            .finished_on = japan_date(now),
            .is_ok = false,
            .reason = std::move(reason)};
}

struct Outcome {
    RunRecord run;
    std::vector<Json> rows;
};

Outcome use_answer(const PlannedJob& planned, const Json& answer, const DeskTools& tools) {
    const Job job = planned.request.job;
    support::Expected<CheckedAnswer> checked = check_answer(job, answer);
    if (!checked) {
        return {.run = failed_run(std::string(grok::job_id(job)), planned.record_subject,
                                  tools.environment.clock(), checked.error().message),
                .rows = {}};
    }
    CheckedAnswer usable = std::move(checked).value();
    std::vector<Json> rows;
    for (Json& row : usable.rows) {
        if (std::optional<Json> proven = proven_row(planned, std::move(row), tools.read_page)) {
            rows.push_back(*std::move(proven));
        } else {
            ++usable.dropped;
        }
    }
    RunRecord run{.job = std::string(grok::job_id(job)),
                  .subject = planned.record_subject,
                  .finished_on = japan_date(tools.environment.clock()),
                  .is_ok = true,
                  .reason = {},
                  .kept = std::ssize(rows),
                  .dropped = usable.dropped};
    return {.run = std::move(run), .rows = std::move(rows)};
}

Progress ask_grok(Database& analysis, const analysis::Outlook* outlook, const PlannedJob& planned,
                  const DeskTools& tools) {
    const support::Expected<Json> answer =
        grok::run_job(*tools.grok, planned.request, tools.environment, tools.limits);
    if (!answer && is_stopping(tools)) return Progress::Stopped;
    const Outcome outcome =
        answer ? use_answer(planned, *answer, tools)
               : Outcome{.run = failed_run(std::string(grok::job_id(planned.request.job)),
                                           planned.record_subject, tools.environment.clock(),
                                           answer.error().message),
                         .rows = {}};
    lapilli::sqlite::Transaction transaction(analysis);
    record_run(analysis, outcome.run, outcome.rows);
    if (planned.request.job == Job::Context && outlook != nullptr)
        add_grok_evidence(analysis, outlook->day, planned.record_subject, outcome.rows);
    transaction.commit();
    return Progress::Worked;
}

Progress ask_writer(Database& analysis, analysis::TrendDay day, const analysis::Topic& topic,
                    const DeskTools& tools) {
    const std::vector<NumberedEvidence> evidence = evidence_for(analysis, day, topic.key);
    const support::Expected<std::string> answer =
        tools.writer->write(writer_instructions(), writer_material(topic.title, evidence));
    if (is_stopping(tools)) return Progress::Stopped;
    support::Expected<std::vector<ContextNote>> notes =
        answer ? read_notes(*answer, topic.title, evidence)
               : support::Expected<std::vector<ContextNote>>(support::Unexpected(answer.error()));
    const support::UtcTime now = tools.environment.clock();
    lapilli::sqlite::Transaction transaction(analysis);
    if (notes) {
        record_notes(analysis, day, topic.key, *notes);
        record_run(analysis,
                   {.job = std::string(kWriterJob),
                    .subject = topic.key,
                    .finished_on = japan_date(now),
                    .is_ok = true,
                    .reason = {},
                    .kept = std::ssize(*notes)},
                   {});
    } else {
        record_run(analysis,
                   failed_run(std::string(kWriterJob), topic.key, now, notes.error().message), {});
    }
    transaction.commit();
    return Progress::Worked;
}

} // namespace

Progress work_once(Database& analysis, const analysis::Outlook* outlook, const DeskTools& tools) {
    ResearchSettings settings = load_settings(analysis);
    if (tools.grok == nullptr) settings.jobs = {}; // 全部「切」と同じ
    if (tools.writer == nullptr) settings.is_writer_enabled = false;
    if (!settings.has_enabled_job() && !settings.is_writer_enabled) return Progress::Idle;
    const support::UtcTime now = tools.environment.clock();
    const std::vector<RunRecord> runs = runs_since(analysis, japan_date(now) - kPlanMemory);
    const std::vector<Miss> misses =
        outlook == nullptr ? std::vector<Miss>() : misses_on(analysis, outlook->day);
    const std::vector<std::string> sampled = outlook == nullptr
                                                 ? std::vector<std::string>()
                                                 : x_sample::sampled_topics(analysis, outlook->day);
    const PlanView input{.settings = settings,
                         .runs = runs,
                         .outlook = outlook,
                         .misses = misses,
                         .sampled = sampled,
                         .now = now};
    if (const std::optional<PlannedJob> planned = next_job(input))
        return ask_grok(analysis, outlook, *planned, tools);
    if (const analysis::TopicOutlook* topic = next_topic_to_write(input))
        return ask_writer(analysis, outlook->day, topic->topic.topic, tools);
    return Progress::Idle;
}

} // namespace tendentia::research
