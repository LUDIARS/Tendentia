// Domain: trend-analysis
#include "analysis/analysis_worker.h"
#include "analysis/daily_run.h"
#include "store/database.h"
#include "testing.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

namespace {

using namespace std::chrono_literals;
using namespace tendentia::analysis;
namespace store = tendentia::trend_store;
namespace support = tendentia::support;
namespace trend = tendentia::trend;
using lapilli::sqlite::Statement;

constexpr TrendDay kFirstDay{std::chrono::year{2026} / 10 / 1};

trend::Source source(const char* id, trend::SourceKind kind, const char* url) {
    return {.id = id, .name = id, .genre = trend::Genre::General, .kind = kind, .url = url};
}

// 名前が並ぶ取得元 1 つと、見出しの取得元 3 つ。毎日 8 時 (日本時間) に巡回した記録を作る
struct Fixture {
    tendentia::testing::TempFolder folder;
    lapilli::sqlite::Database trends = tendentia::store::open_database(folder.path());
    lapilli::sqlite::Database analysis = open_analysis_database(folder.path());

    Fixture() {
        trend::CrawlerConfig config;
        config.sources = {
            source("wiki", trend::SourceKind::WikipediaTop, "https://ja.wikipedia.org"),
            source("a", trend::SourceKind::Rss, "https://a.example/"),
            source("b", trend::SourceKind::Rss, "https://b.example/"),
            source("c", trend::SourceKind::Rss, "https://c.example/")};
        store::save_crawler_config(trends, config);
    }

    static support::UtcTime crawled_at(int day) {
        return start_of(kFirstDay + std::chrono::days(day)) + 1h;
    }

    void record(int day, const char* source_id, std::vector<trend::RawItem> items) {
        for (std::size_t at = 0; at < items.size(); ++at)
            items[at].rank = static_cast<std::int64_t>(at) + 1;
        store::record_snapshot(trends, {.source_id = source_id,
                                        .genre = trend::Genre::General,
                                        .fetched_at = support::iso_text(crawled_at(day)),
                                        .items = std::move(items),
                                        .error = std::nullopt});
    }

    // 「毎日の話題」はずっと残り、「一日の話題 n」はその日だけで消える
    void crawl(int day, bool has_wiki = true) {
        if (has_wiki) {
            std::vector<trend::RawItem> names;
            for (int i = 0; i < 6; ++i)
                names.push_back(name("毎日の話題" + std::string(1, static_cast<char>('a' + i)),
                                     1000 + 10 * day + i));
            for (int i = 0; i < 6; ++i)
                names.push_back(
                    name("一日の話題" + std::to_string(day) + "の" + std::to_string(i), 50));
            record(day, "wiki", std::move(names));
        }
        for (const char* id : {"a", "b", "c"}) record(day, id, {item("あれこれ", std::nullopt)});
    }

    static trend::RawItem item(std::string title, std::optional<std::string> metric) {
        return {.title = std::move(title),
                .subtitle = "@someone",
                .url = "https://secret.example/@someone/1",
                .metric = std::move(metric)};
    }

    static trend::RawItem name(std::string title, int views) {
        return item(std::move(title), std::to_string(views) + " 閲覧");
    }

    int run(int day) {
        return run_due_days(trends, analysis, crawled_at(day) + 1h, [] { return false; });
    }

    std::int64_t count(const char* sql) {
        std::int64_t found = 0;
        analysis.prepare(sql).for_each([&](const Statement& row) { found = row.column_int64(0); });
        return found;
    }
};

const RecordedForecast* find_stay(const std::vector<RecordedForecast>& forecasts,
                                  const std::string& key, int horizon) {
    const auto found = std::ranges::find_if(forecasts, [&](const RecordedForecast& forecast) {
        return forecast.topic_key == key && forecast.subject == kStaySubject &&
               forecast.horizon_days == horizon;
    });
    return found == forecasts.end() ? nullptr : &*found;
}

} // namespace

TENDENTIA_TEST("1 日の解析: 残っている記録を古い日からたどり、続く話題と消える話題を見分ける") {
    Fixture fixture;
    for (int day = 0; day < 20; ++day) fixture.crawl(day);
    TENDENTIA_CHECK(fixture.run(19) == 20);
    TENDENTIA_CHECK(fixture.run(19) == 0); // 同じ日は 1 度だけ

    const TrendDay today = kFirstDay + std::chrono::days(19);
    const auto forecasts = forecasts_on(fixture.analysis, today);
    const RecordedForecast* const stays = find_stay(forecasts, "毎日の話題a", 1);
    const RecordedForecast* const leaves = find_stay(forecasts, "一日の話題19の0", 1);
    TENDENTIA_CHECK(stays != nullptr && stays->value > 0.95);
    TENDENTIA_CHECK(leaves != nullptr && leaves->value < 0.05);

    // 3 日後の予測は、答えの出ていない最近の日を使わずに作る
    const Scores replay = scores_on(fixture.analysis, today, true);
    TENDENTIA_CHECK(replay.stay.size() == 3 && replay.stay[0].is_useful());
    TENDENTIA_CHECK(replay.stay[0].brier < 0.1 && replay.stay[0].unchanged_brier > 0.3);
    TENDENTIA_CHECK(!replay.amount.empty() && replay.amount[0].count > 0);
    // 前もって出したのは今日の分だけなので、答えはまだ無い
    TENDENTIA_CHECK(scores_on(fixture.analysis, today, false).stay.empty());

    const auto outlook = read_outlook(fixture.analysis);
    TENDENTIA_CHECK(outlook && outlook->day == today && outlook->stay_shortage.empty());
    TENDENTIA_CHECK(outlook->topics.size() == 12);
}

TENDENTIA_TEST("1 日の解析: 前もって出した予測は、期限が来ると次の日の記録で答え合わせされる") {
    Fixture fixture;
    for (int day = 0; day < 20; ++day) fixture.crawl(day);
    fixture.run(19);
    fixture.crawl(20);
    TENDENTIA_CHECK(fixture.run(20) == 1);
    const Scores scores = scores_on(fixture.analysis, kFirstDay + std::chrono::days(20), false);
    TENDENTIA_CHECK(scores.stay.size() == 1 && scores.stay[0].horizon_days == 1);
    TENDENTIA_CHECK(scores.stay[0].count == 12 && scores.stay[0].brier < 0.05);
}

TENDENTIA_TEST("1 日の解析: 取得元が取れなかった日は、消えたとは言わずに答えを空ける") {
    Fixture fixture;
    fixture.crawl(0);
    fixture.crawl(1, false);
    fixture.run(1);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(*) FROM analysis_followups") == 12);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(is_listed) FROM analysis_followups") == 0);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(*) FROM analysis_forecasts") == 0);
    TENDENTIA_CHECK_TEXT(read_outlook(fixture.analysis)->stay_shortage,
                         "過去の話題が 0 件で、30 件に足りない");
}

TENDENTIA_TEST("1 日の解析: 巡回の途中では始めず、終わるころに 1 度だけ記録する") {
    Fixture fixture;
    fixture.crawl(0);
    const auto never = [] { return false; };
    TENDENTIA_CHECK(
        run_due_days(fixture.trends, fixture.analysis, Fixture::crawled_at(0) + 5min, never) == 0);
    TENDENTIA_CHECK(
        run_due_days(fixture.trends, fixture.analysis, Fixture::crawled_at(0) + 31min, never) == 1);
}

TENDENTIA_TEST("記録: 予測は書き換えられず、URL とアカウント名はどこにも残らない") {
    Fixture fixture;
    for (int day = 0; day < 8; ++day) fixture.crawl(day);
    fixture.run(7);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(*) FROM analysis_forecasts") > 0);
    bool is_refused = false;
    try {
        fixture.analysis.exec("UPDATE analysis_forecasts SET value = 1");
    } catch (const lapilli::sqlite::Error&) {
        is_refused = true;
    }
    TENDENTIA_CHECK(is_refused);
    for (const char* table : {"analysis_days", "analysis_topics", "analysis_signals",
                              "analysis_followups", "analysis_forecasts"}) {
        fixture.analysis.prepare(std::string("SELECT * FROM ") + table)
            .for_each([](const Statement& row) {
                for (int column = 0; column < row.column_count(); ++column) {
                    const std::string text = row.column_text(column);
                    TENDENTIA_CHECK(!text.contains("secret.example") && !text.contains("someone"));
                }
            });
    }
}

TENDENTIA_TEST("記録: 古い日は、話題も予測も答え合わせもまとめて消える") {
    Fixture fixture;
    for (int day = 0; day < 8; ++day) fixture.crawl(day);
    fixture.run(7);
    prune_days_before(fixture.analysis, kFirstDay + std::chrono::days(7));
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(*) FROM analysis_days") == 1);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(DISTINCT day) FROM analysis_forecasts") == 1);
    TENDENTIA_CHECK(fixture.count("SELECT COUNT(*) FROM analysis_followups") == 0);
}

TENDENTIA_TEST("解析のスレッド: 記録が進むと見通しを差し替え、止めるとすぐに終わる") {
    Fixture fixture;
    for (int day = 0; day < 5; ++day) fixture.crawl(day);
    AnalysisWorker worker({.data_dir = fixture.folder.path(),
                           .report = [](const std::string&) {},
                           .first_check = 1ms,
                           .check_interval = 1ms,
                           .clock = [] { return Fixture::crawled_at(4) + 1h; }});
    for (int tries = 0; tries < 2'000 && !worker.latest(); ++tries)
        std::this_thread::sleep_for(5ms);
    TENDENTIA_CHECK(worker.latest() && worker.latest()->day == kFirstDay + std::chrono::days(4));
}
