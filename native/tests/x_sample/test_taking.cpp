// Domain: trend-analysis
// X には 1 度もつながない。作り物の投稿を返す相手と、決まった応答の文字列だけで確かめる
#include "analysis/analysis_store.h"
#include "testing.h"
#include "x_sample/x_client.h"
#include "x_sample/x_desk.h"
#include "x_sample/x_worker.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;
using namespace tendentia;
using namespace tendentia::x_sample;
using portus::Json;

struct Asked {
    std::string query;
    TimeSpan span;
    int size = 0;
};

class FakeX final : public PostSource {
public:
    support::Expected<PostCounts> count_posts(const std::string& query,
                                              support::UtcTime until) override {
        asked.push_back({.query = query, .span = {.from = until - 48h, .until = until}, .size = 0});
        if (is_down) return support::failure("X に届きません");
        return PostCounts{.last_day = 1'200, .day_before = 300};
    }
    support::Expected<std::vector<SampledPost>> sample_posts(const std::string& query,
                                                             const TimeSpan& span,
                                                             int size) override {
        asked.push_back({.query = query, .span = span, .size = size});
        if (is_down) return support::failure("X に届きません");
        std::vector<SampledPost> posts;
        for (int i = 0; i < size; ++i) {
            const bool writes_age = i % 5 == 0;
            posts.push_back({.author = std::to_string(next_author++),
                             .profile = !writes_age              ? "ねこ"
                                        : query == usual_query() ? (i % 2 == 0 ? "20代" : "40代")
                                                                 : "20代 ゲーマー"});
        }
        return posts;
    }

    std::vector<Asked> asked;
    bool is_down = false;
    int next_author = 1;
};

const support::UtcTime morning = support::time_from_iso("2026-12-25T01:30:00.000Z").value();
const analysis::TrendDay first_day = analysis::day_from_text("2026-12-25").value();

analysis::Outlook outlook_with(const std::vector<std::string>& moving) {
    analysis::Outlook outlook;
    outlook.day = first_day;
    for (const std::string& key : moving) {
        analysis::TopicOutlook& topic = outlook.topics.emplace_back();
        topic.topic.topic.key = key;
        topic.topic.topic.title = key;
        topic.topic.momentum = analysis::Momentum::New;
    }
    return outlook;
}

struct Fixture {
    testing::TempFolder folder;
    lapilli::sqlite::Database analysis = analysis::open_analysis_database(folder.path());
    FakeX source;
    analysis::Outlook outlook = outlook_with({"星空", "月夜", "朝焼け"});

    explicit Fixture(int cap_dollars) {
        ensure_x_tables(analysis);
        XSettings settings;
        settings.is_enabled = true;
        settings.monthly_cap_dollars = cap_dollars;
        save_x_settings(analysis, settings);
    }

    int work_until_idle(support::UtcTime now = morning) {
        int steps = 0;
        while (work_once(analysis, &outlook, source, now) != Progress::Idle) ++steps;
        return steps;
    }
};

Json parse(const char* text) { return Json::parse(text); }

} // namespace

TENDENTIA_TEST("設定: はじめは切。上限額が無いまま入れられず、量は範囲の中だけ") {
    TENDENTIA_CHECK(!XSettings().is_enabled && !XSettings().monthly_cap_dollars);
    XSettings settings;
    settings.is_enabled = true;
    TENDENTIA_CHECK_TEXT(read_x_settings(to_json(settings)).error().message,
                         "X から取るには、月の上限額を入力してください");
    settings.monthly_cap_dollars = 140;
    TENDENTIA_CHECK(*read_x_settings(to_json(settings)) == settings);
    settings.topics_per_day = 21;
    TENDENTIA_CHECK_TEXT(read_x_settings(to_json(settings)).error().message,
                         "標本を取る話題は 0〜20 の整数で入力してください");
    // 話題 2 × 100 件 × 30 日 = 90 ドル、ふだん 500 件 × 30/7 週 = 32.13 ドル、件数 40 × 30 回 = 6
    // ドル
    TENDENTIA_CHECK(monthly_cost(XSettings()) == 128'130'000);
}

TENDENTIA_TEST(
    "取る順番: ふだんの標本、選んだ 2 話題の件数と標本、残りの件数。使った額を台帳に残す") {
    Fixture fixture(140);
    TENDENTIA_CHECK(fixture.work_until_idle() == 5 + 2 * (1 + 4) + 1);
    const std::vector<Asked>& asked = fixture.source.asked;
    TENDENTIA_CHECK(asked.at(0).query == usual_query() && asked.at(0).size == 100);
    TENDENTIA_CHECK(asked.at(4).span.from > morning - 168h &&
                    asked.at(4).span.until < asked.at(3).span.from);
    TENDENTIA_CHECK_TEXT(asked.at(5).query, "\"星空\" lang:ja -is:retweet");
    TENDENTIA_CHECK(asked.at(6).size == 25 && asked.at(6).span.until == morning - 30min &&
                    asked.at(9).span.from == morning - 30min - 24h);
    TENDENTIA_CHECK_TEXT(asked.back().query, "\"朝焼け\" lang:ja -is:retweet");
    TENDENTIA_CHECK(spent_in_month(fixture.analysis, morning) == 700 * 15'000 + 3 * 5'000);
    TENDENTIA_CHECK(spent_in_month(fixture.analysis, morning + std::chrono::days(20)) == 0);

    const XState state = XBoard(fixture.folder.path(), "").read(morning);
    TENDENTIA_CHECK(state.usual_people == 500 && !state.is_over_cap && state.stopped_by.empty());
}

TENDENTIA_TEST("上限額: 次の 1 回が収まらなければ、取りに行く前に止まる") {
    Fixture fixture(2); // ふだんの標本 1 回で 1.5 ドル
    TENDENTIA_CHECK(fixture.work_until_idle() == 1);
    TENDENTIA_CHECK(fixture.source.asked.size() == 1);
    TENDENTIA_CHECK(XBoard(fixture.folder.path(), "").read(morning).is_over_cap);
    XSettings closed;
    save_x_settings(fixture.analysis, closed);
    TENDENTIA_CHECK(fixture.work_until_idle(morning + std::chrono::days(20)) ==
                    0); // 切なら動かない
}

TENDENTIA_TEST("失敗: いちばん高い額のまま残し、続けて 3 回でその日は止める") {
    Fixture fixture(140);
    fixture.source.is_down = true;
    TENDENTIA_CHECK(fixture.work_until_idle() == 3);
    TENDENTIA_CHECK(spent_in_month(fixture.analysis, morning) == 3 * 100 * 15'000);
    TENDENTIA_CHECK_TEXT(XBoard(fixture.folder.path(), "").read(morning).stopped_by,
                         "X に届きません");
}

TENDENTIA_TEST("続けて見る: 年代を書いた人が足りない話題は次の日も取り、3 日で見切る") {
    Fixture fixture(1'000);
    analysis::record_day(fixture.analysis, first_day, morning, {});
    (void)fixture.work_until_idle();
    // 100 件の標本で、年代を書いたのは 20 人。30 人に足りない
    const auto today = XBoard(fixture.folder.path(), "").read(morning).topics;
    TENDENTIA_CHECK_TEXT(today.at("星空").age_shortage,
                         "年代を書いた人が 20 人で、30 人に足りない");
    TENDENTIA_CHECK(today.at("星空").speaking && today.at("星空").speaking->high == 1'200);
    TENDENTIA_CHECK(today.at("朝焼け").counts && today.at("朝焼け").sampled_people == 0);

    const analysis::TrendDay next = first_day + std::chrono::days(1);
    fixture.outlook = outlook_with({"新顔", "月夜", "星空"});
    fixture.outlook.day = next;
    fixture.source.asked.clear();
    (void)fixture.work_until_idle(morning + 24h);
    analysis::record_day(fixture.analysis, next, morning + 24h, {});
    const auto topics = XBoard(fixture.folder.path(), "").read(morning + 24h).topics;
    TENDENTIA_CHECK(topics.at("新顔").sampled_people == 0); // 続きの要る 2 話題が先
    const TopicEstimate& star = topics.at("星空");
    TENDENTIA_CHECK(star.ages && star.ages->declared == 40 && star.sampled_people == 200);
    TENDENTIA_CHECK(star.ages->lift.at(1).low > 1.3 && star.age_shortage.empty());
    TENDENTIA_CHECK(star.ages->lift.at(3).high < 0.3);
    TENDENTIA_CHECK(star.groups.empty()); // ふだんの標本に、ゲームをする人が足りない

    // まだ足りなくても、3 日見た話題はもう取らない
    std::vector<RequestRecord> requests;
    for (int day = 1; day <= 3; ++day)
        requests.push_back({.kind = RequestKind::TopicSample,
                            .subject = "月夜",
                            .day = next - std::chrono::days(day),
                            .is_ok = true,
                            .reason = {}});
    const std::map<std::string, Tally> followed{{"月夜", {}}};
    XSettings settings;
    settings.is_enabled = true;
    settings.usual_per_week = 0;
    settings.topics_per_day = 1;
    const auto step = [&] {
        return next_step({.settings = settings,
                          .outlook = &fixture.outlook,
                          .requests = requests,
                          .followed = followed,
                          .now = morning + 24h});
    };
    TENDENTIA_CHECK_TEXT(step()->topic_key, "新顔");
    requests.pop_back();
    TENDENTIA_CHECK_TEXT(step()->topic_key, "月夜");
}

TENDENTIA_TEST("X の応答: 件数を 24 時間ごとに足し、投稿は書いた人とプロフィールだけを読む") {
    const auto counts =
        read_counts(parse(R"({"data":[{"start":"2026-12-23T02:00:00.000Z","post_count":7},)"
                          R"({"start":"2026-12-24T00:00:00.000Z","post_count":3},)"
                          R"({"start":"2026-12-24T01:00:00.000Z","tweet_count":5}],"meta":{}})"),
                    morning - 30min);
    TENDENTIA_CHECK(counts && counts->last_day == 5 && counts->day_before == 10);
    TENDENTIA_CHECK(!read_counts(parse(R"({"data":[{"start":"x","post_count":7}]})"), morning));
    TENDENTIA_CHECK(!read_counts(parse(R"({"title":"Unauthorized"})"), morning));

    const auto posts = read_posts(
        parse(R"({"data":[{"id":"1","author_id":"9","text":"本文"},{"id":"2","author_id":"8"}],)"
              R"("includes":{"users":[{"id":"9","username":"n","description":"20代"}]},)"
              R"("meta":{"result_count":2}})"));
    TENDENTIA_CHECK(posts && posts->size() == 2);
    TENDENTIA_CHECK_TEXT(posts->front().profile, "20代");
    TENDENTIA_CHECK_TEXT(posts->back().profile, "");
    TENDENTIA_CHECK(read_posts(parse(R"({"meta":{"result_count":0}})"))->empty());
    TENDENTIA_CHECK(!read_posts(parse(R"({"errors":[]})")));
}

TENDENTIA_TEST("X の鍵と検索の言葉: 鍵が無ければ理由を返し、題名の引用符で検索の形を壊さない") {
    const auto key = [](std::optional<std::string> written) {
        return read_x_key([written](const char*) { return written; });
    };
    TENDENTIA_CHECK_TEXT(key(std::nullopt).error().message,
                         "X はまだつながっていません (鍵が無い)");
    TENDENTIA_CHECK_TEXT(key("short").error().message, "X はまだつながっていません (鍵の形が違う)");
    TENDENTIA_CHECK_TEXT(key(" not-a-real-key-for-tests ").value(), "not-a-real-key-for-tests");
    TENDENTIA_CHECK_TEXT(topic_query("a\" OR \"b"), "\"a  OR  b\" lang:ja -is:retweet");
}

TENDENTIA_TEST("取るスレッド: 入れた設定で動き、止めるとすぐ終わる") {
    const testing::TempFolder folder;
    XSettings settings;
    settings.is_enabled = true;
    settings.monthly_cap_dollars = 5;
    const XBoard board(folder.path(), "");
    board.save(settings);
    {
        const XWorker worker(
            {.data_dir = folder.path(),
             .latest_outlook = [] { return nullptr; },
             .make_source = [](const CancelFlag&) { return std::make_unique<FakeX>(); },
             .report = [](const std::string& message) { testing::fail("", 0, message); },
             .check_interval = 5ms,
             .pause = 1ms,
             .clock = [] { return morning; }});
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (!board.read(morning).is_over_cap && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(5ms);
    }
    const XState state = board.read(morning);
    TENDENTIA_CHECK(state.spent == 3 * 100 * 15'000 && state.usual_people == 300);
}
