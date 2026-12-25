// Domain: trend-analysis
// 偽の Grok と偽の書き手だけを相手にする。本物は動かさない
#include "analysis/cause_store.h"
#include "research/desk.h"
#include "testing.h"
#include "x_sample/x_store.h"

#include <chrono>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <utility>

namespace {

using namespace std::chrono_literals;
using namespace tendentia;
using namespace tendentia::research;
using grok::Job;
using portus::Json;

support::UtcTime at(const char* text) { return support::time_from_iso(text).value(); }

class FakeGrok final : public grok::GrokJobLauncher {
public:
    std::string answer; // 空なら失敗する
    std::vector<Json> asked;

    support::Expected<grok::RunStatus> launch(const grok::LaunchRequest& request) override {
        Json inputs = Json::object({{"call", std::string(grok::call_name(request.job.job))}});
        for (const auto& [name, value] : request.job.inputs) inputs.set(name, value);
        asked.push_back(std::move(inputs));
        if (answer.empty())
            return grok::RunStatus{.state = grok::RunState::Refused, .error = "test_refused"};
        std::ofstream(request.save_path, std::ios::binary) << answer;
        return grok::RunStatus{.state = grok::RunState::Completed, .error = {}};
    }
    support::Expected<std::optional<support::UtcTime>> started_at(const std::string&) override {
        return std::optional<support::UtcTime>();
    }
    void close(const std::string&) override {}
};

class FakeWriter final : public ContextWriter {
public:
    std::string answer;
    std::vector<std::string> materials;

    support::Expected<std::string> write(const std::string&, const std::string& material) override {
        materials.push_back(material);
        if (answer.empty()) return support::failure("書き手に届きません");
        return answer;
    }
};

// 12/25 の朝に、動いている話題 2 つを記録したところから始める
struct Fixture {
    testing::TempFolder folder;
    lapilli::sqlite::Database analysis = analysis::open_analysis_database(folder.path() / "data");
    analysis::TrendDay day = analysis::day_from_text("2026-12-25").value();
    support::UtcTime now = at("2026-12-25T01:00:00.000Z"); // 日本の 10 時
    FakeGrok grok;
    FakeWriter writer;
    std::map<std::string, std::string> pages;
    ResearchSettings settings = default_settings();

    Fixture() {
        ensure_research_tables(analysis);
        std::vector<analysis::RecordedTopic> topics;
        std::vector<analysis::TopicCause> causes;
        for (const char* name : {"星空ロボ", "架空祭り"}) {
            topics.push_back({.topic = {.key = name,
                                        .title = name,
                                        .best_rank = 1,
                                        .site_count = name == std::string("星空ロボ") ? 5U : 3U,
                                        .source_ids = {"a"},
                                        .amounts = {}},
                              .first_day = day,
                              .is_start_known = true,
                              .momentum = analysis::Momentum::New});
            analysis::TopicCause& cause = causes.emplace_back();
            cause.topic_key = name;
            cause.cause.started_at = at("2026-12-24T03:00:00.000Z");
            cause.cause.evidence = {{.text = std::string(name) + "の続編を発表",
                                     .site = "s",
                                     .site_name = "架空新聞",
                                     .genre = trend::Genre::General,
                                     .at = cause.cause.started_at}};
        }
        analysis::record_day(analysis, day, at("2026-12-24T23:00:00.000Z"), topics);
        analysis::record_causes(analysis, day, causes);
    }

    void enable(Job job) { settings.jobs.at(static_cast<std::size_t>(job)).is_enabled = true; }

    Progress step(bool is_running = true) {
        save_settings(analysis, settings);
        const auto outlook = analysis::read_outlook(analysis);
        const DeskTools tools{
            .grok = &grok,
            .writer = &writer,
            .read_page = [this](const std::string& url) -> support::Expected<std::string> {
                const auto page = pages.find(url);
                if (page == pages.end()) return support::failure("HTTP 404");
                return page->second;
            },
            .environment = {.work_dir = folder.path() / "grok",
                            .wait = [is_running](std::chrono::milliseconds) { return is_running; },
                            .clock = [this] { return now; }}};
        return work_once(analysis, outlook ? &*outlook : nullptr, tools);
    }

    std::vector<RunRecord> runs() { return runs_since(analysis, day - std::chrono::days(40)); }
};

const std::string kContextAnswer =
    R"({"findings":[
      {"kind":"trigger","claim":"続編の放送日が決まった","where":"web","url":"https://n.example/1",
       "at":"2026-12-24T12:00:00+09:00"},
      {"kind":"trigger","claim":"開けないページの話","where":"web","url":"https://n.example/404",
       "at":"2026-12-24T12:00:00+09:00"},
      {"kind":"reaction","claim":"驚く声が多い","where":"x","url":null,
       "at":"2026-12-24T12:00:00+09:00"}],"other_meanings":[],"missing":[]})";

} // namespace

TENDENTIA_TEST("机: はじめは全部「切」なので、Grok も Claude も呼ばない") {
    Fixture fixture;
    TENDENTIA_CHECK(fixture.step() == Progress::Idle);
    TENDENTIA_CHECK(fixture.grok.asked.empty() && fixture.writer.materials.empty());
    TENDENTIA_CHECK(load_settings(fixture.analysis) == default_settings());
}

TENDENTIA_TEST("机: 広がりの大きい話題から理由を調べ、ページで確かめた行だけを証拠に足す") {
    Fixture fixture;
    fixture.enable(Job::Context);
    fixture.settings.is_writer_enabled = true;
    fixture.grok.answer = kContextAnswer;
    fixture.pages["https://n.example/1"] =
        R"(<time datetime="2026-12-24T12:00:00+09:00"></time>星空ロボの放送日)";
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK_TEXT(fixture.grok.asked.at(0).dump(),
                         R"({"call":"grok-trend-context","topic":"星空ロボ",)"
                         R"("from":"2026-12-23T12:00:00+09:00","to":"2026-12-25T08:00:00+09:00"})");
    const auto runs = fixture.runs();
    TENDENTIA_CHECK(runs.size() == 1 && runs[0].is_ok && runs[0].kept == 1 && runs[0].dropped == 2);
    const auto evidence = evidence_for(fixture.analysis, fixture.day, "星空ロボ");
    TENDENTIA_CHECK(evidence.size() == 2 && evidence[1].site_name == "n.example");
    const auto outlook = analysis::read_outlook(fixture.analysis).value();
    TENDENTIA_CHECK(outlook.topics[0].cause->cause.evidence[1].is_from_grok);

    // 2 つ目の話題はページが無いので何も残らない。そのあとで、2 つの話題の文を書いてもらう
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK(fixture.runs().back().kept == 0);
    fixture.writer.answer = R"({"sentences":[{"text":"続編の放送日が決まった","evidence":[2]}]})";
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK(fixture.writer.materials.at(0).contains("続編の放送日が決まった"));
    TENDENTIA_CHECK(!fixture.writer.materials.at(0).contains("https://"));
    TENDENTIA_CHECK(notes_on(fixture.analysis, fixture.day).at("星空ロボ").size() == 1);
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK(fixture.step() == Progress::Idle);
}

TENDENTIA_TEST(
    "机: 母数の手がかりは、X の標本を取った話題だけに頼み、ページに値のある資料だけを残す") {
    Fixture fixture;
    fixture.enable(Job::Population);
    TENDENTIA_CHECK(fixture.step() == Progress::Idle);
    x_sample::add_tally(fixture.analysis, fixture.day, "架空祭り", {});
    const auto source = [](const char* value, const char* page) {
        return std::format(
            R"({{"scope":"祭りの来場者","measure":"来場者数","value":"{}","unit":"万人",)"
            R"("group":"全体","region":"日本","sample_size":"","period":"2025年",)"
            R"("publisher":"架空市","url":"https://n.example/{}"}})",
            value, page);
    };
    fixture.grok.answer = R"({"sources":[)" + source("12.5", "1") + "," + source("99", "1") + "]}";
    fixture.pages["https://n.example/1"] = "来場者数は 12.5 万人でした";
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK_TEXT(fixture.grok.asked.front().at("topic").as_string(), "架空祭り");
    TENDENTIA_CHECK_TEXT(fixture.grok.asked.front().at("genre").as_string(), "総合 (検索・閲覧)");
    TENDENTIA_CHECK(fixture.runs().front().kept == 1 && fixture.runs().front().dropped == 1);
    TENDENTIA_CHECK_TEXT(population_sources(fixture.analysis, fixture.day).at("架空祭り").front(),
                         "祭りの来場者: 12.5万人 (全体、日本、2025年、架空市)");
    TENDENTIA_CHECK(fixture.step() == Progress::Idle);
}

TENDENTIA_TEST("机: 続けて 3 回失敗すると、その日は Grok を呼ばず、次の日にまた始める") {
    Fixture fixture;
    fixture.enable(Job::Daily);
    fixture.enable(Job::AudienceDaily);
    fixture.enable(Job::Context);
    for (int i = 0; i < 3; ++i) TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK(fixture.step() == Progress::Idle && fixture.grok.asked.size() == 3);
    TENDENTIA_CHECK(is_stopped_today(fixture.runs(), false, fixture.day));
    TENDENTIA_CHECK_TEXT(fixture.runs().back().reason, "Concordia が断りました: test_refused");
    fixture.now += 24h;
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
}

TENDENTIA_TEST("机: 1 日の上限を守り、止められたときは記録せずに戻る") {
    Fixture fixture;
    fixture.enable(Job::Context);
    fixture.settings.jobs.at(static_cast<std::size_t>(Job::Context)).daily_cap = 1;
    TENDENTIA_CHECK(fixture.step(false) == Progress::Stopped && fixture.runs().empty());
    fixture.grok.answer = R"({"findings":[]})";
    TENDENTIA_CHECK(fixture.step() == Progress::Worked);
    TENDENTIA_CHECK(fixture.step() == Progress::Idle);
}

TENDENTIA_TEST("予定: 定期の仕事は決めた時刻から 1 回だけ頼み、月の仕事は失敗しても 3 日まで試す") {
    ResearchSettings settings = default_settings();
    std::vector<RunRecord> runs;
    const auto next = [&](const char* time) {
        return next_job(
            {.settings = settings, .runs = runs, .misses = {}, .sampled = {}, .now = at(time)});
    };
    settings.jobs.at(static_cast<std::size_t>(Job::Daily)).is_enabled = true;
    TENDENTIA_CHECK(!next("2026-12-24T22:04:00.000Z")); // 7:04
    const auto daily = next("2026-12-24T22:05:00.000Z");
    TENDENTIA_CHECK(daily && daily->record_subject == "2026-12-25");
    TENDENTIA_CHECK_TEXT(daily->request.inputs[0].second.as_string(), "2026-12-24T07:00:00+09:00");
    runs.push_back({.job = "T-1",
                    .subject = "2026-12-25",
                    .finished_on = japan_date(at("2026-12-25T00:00:00.000Z")),
                    .is_ok = true,
                    .reason = {}});
    TENDENTIA_CHECK(!next("2026-12-25T03:00:00.000Z"));

    settings = default_settings();
    settings.jobs.at(static_cast<std::size_t>(Job::CauseSamples)).is_enabled = true;
    runs.clear();
    for (int day = 2; day < 5; ++day) {
        const auto planned = next(("2026-12-0" + std::to_string(day) + "T00:00:00.000Z").c_str());
        TENDENTIA_CHECK(planned && planned->record_subject == "2026-12-01");
        TENDENTIA_CHECK(planned->request.inputs.back().second.as_number() == 30);
        runs.push_back(
            {.job = "T-5",
             .subject = "2026-12-01",
             .finished_on =
                 planned ? japan_date(
                               at(("2026-12-0" + std::to_string(day) + "T00:00:00.000Z").c_str()))
                         : analysis::TrendDay{},
             .is_ok = false,
             .reason = {}});
    }
    TENDENTIA_CHECK(!next("2026-12-06T00:00:00.000Z"));
}

TENDENTIA_TEST("設定: 書いた形で読め、直すところは日本語で返す") {
    ResearchSettings settings = default_settings();
    settings.jobs.at(5).is_enabled = true;
    settings.jobs.at(5).daily_cap = 7;
    settings.writer_daily_cap = 3;
    TENDENTIA_CHECK(read_settings(to_json(settings)).value() == settings);
    Json written = to_json(settings);
    written.set("writer", Json::object({{"enabled", true}, {"dailyCap", 0}}));
    TENDENTIA_CHECK_TEXT(read_settings(written).error().message,
                         "理由の文: 1 日の上限は 1〜50 の整数で入力してください");
    TENDENTIA_CHECK(!read_settings(Json()));
}
