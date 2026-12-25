// Domain: trend-crawler
#include "crawl/crawl_worker.h"
#include "store/database.h"
#include "testing.h"
#include "trend_store/overview.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <latch>

namespace {

using namespace std::chrono_literals;
using namespace tendentia::crawl;
namespace store = tendentia::trend_store;
namespace support = tendentia::support;
namespace trend = tendentia::trend;
using tendentia::trend_source::Ranking;

support::UtcTime at(const char* text) { return support::time_from_iso(text).value(); }

Ranking titles(std::initializer_list<const char*> names) {
    Ranking ranking;
    for (const char* name : names)
        ranking.push_back({.rank = std::ssize(ranking) + 1,
                           .title = name,
                           .subtitle = std::nullopt,
                           .url = std::nullopt,
                           .metric = std::nullopt});
    return ranking;
}

trend::Source source(const char* id, const char* url, bool is_enabled = true) {
    return {.id = id, .name = id, .url = url, .is_enabled = is_enabled};
}

trend::CrawlerConfig small_config() {
    trend::CrawlerConfig config;
    config.sources = {source("a1", "https://a.example/1"), source("a2", "https://a.example/2"),
                      source("b1", "https://b.example/1"),
                      source("off", "https://off.example/", false)};
    return config;
}

HostPacer no_wait() {
    return HostPacer([](std::chrono::milliseconds) { return true; });
}

struct Fixture {
    tendentia::testing::TempFolder folder;
    lapilli::sqlite::Database database = tendentia::store::open_database(folder.path());

    explicit Fixture(const trend::CrawlerConfig& config = small_config()) {
        store::save_crawler_config(database, config);
    }
    CrawlResult crawl(const char* time, const SourceFetcher& fetch) {
        HostPacer pacer = no_wait();
        return crawl_trends(database, {.now = at(time), .only_source_id = std::nullopt}, fetch,
                            pacer)
            .value();
    }
};

} // namespace

TENDENTIA_TEST("巡回: 1 つの失敗はほかを止めず、前回に成功した分を出したまま理由を載せる") {
    Fixture fixture;
    fixture.crawl("2026-10-14T00:00:00.000Z",
                  [](const auto&, auto, auto) { return titles({"前の話題"}); });
    const CrawlResult result =
        fixture.crawl("2026-10-14T03:00:00.000Z",
                      [](const trend::Source& target, auto, auto) -> support::Expected<Ranking> {
                          if (target.id == "a1") return support::failure("HTTP 503 ");
                          if (target.id == "a2") return Ranking{};
                          return titles({"新しい話題"});
                      });
    TENDENTIA_CHECK_TEXT(to_json(result).dump(),
                         R"({"crawledAt":"2026-10-14T03:00:00.000Z","ok":1,"failed":[)"
                         R"({"sourceId":"a1","error":"HTTP 503 "},)"
                         R"({"sourceId":"a2","error":"一覧が空でした"}]})");
    const trend::Overview overview = store::build_overview(
        fixture.database, store::load_crawler_config(fixture.database).value());
    const trend::SourceRanking& failed = overview.genres.at(0).sources.at(0);
    TENDENTIA_CHECK_TEXT(failed.error.value(), "HTTP 503 ");
    TENDENTIA_CHECK_TEXT(failed.items.at(0).item.title, "前の話題");
    TENDENTIA_CHECK_TEXT(failed.fetched_at.value(), "2026-10-14T00:00:00.000Z");
}

TENDENTIA_TEST("巡回: 決めた件数で切り、保つ日数より古い履歴を消す") {
    trend::CrawlerConfig config = small_config();
    config.items_per_source = 2;
    config.retention_days = 1;
    Fixture fixture(config);
    const SourceFetcher three = [](const auto&, auto, auto) { return titles({"1", "2", "3"}); };
    fixture.crawl("2026-10-01T00:00:00.000Z", three);
    fixture.crawl("2026-10-14T00:00:00.000Z", three);
    const auto snapshots = store::latest_ok_snapshots(fixture.database, "a1", 9);
    TENDENTIA_CHECK(snapshots.size() == 1);
    TENDENTIA_CHECK(snapshots.at(0).items.size() == 2);
}

TENDENTIA_TEST("巡回: 同じサイトが続かないように並べ、足りない間隔だけ待つ") {
    Fixture fixture;
    std::chrono::steady_clock::time_point clock;
    std::vector<std::chrono::milliseconds> waits;
    HostPacer pacer(
        [&](std::chrono::milliseconds wait) {
            waits.push_back(wait);
            clock += wait;
            return true;
        },
        [&] { return clock; }, 3s);
    std::vector<std::string> order;
    const SourceFetcher fetch = [&](const trend::Source& target, auto, auto) {
        order.push_back(target.id);
        clock += 1s;
        return titles({"A"});
    };
    const CrawlRequest request{.now = at("2026-10-14T00:00:00.000Z"),
                               .only_source_id = std::nullopt};
    TENDENTIA_CHECK(crawl_trends(fixture.database, request, fetch, pacer).has_value());
    TENDENTIA_CHECK((order == std::vector<std::string>{"a1", "b1", "a2"}));
    // a1 と b1 の取得で 2 秒経っているので、残りの 1 秒だけ
    TENDENTIA_CHECK((waits == std::vector<std::chrono::milliseconds>{1s}));
    TENDENTIA_CHECK(host_gap("www.reddit.com", 3s) == 15s);
}

TENDENTIA_TEST("巡回の時刻: 間隔が経つまでと、直前の試みから 30 分は動かない") {
    trend::CrawlerConfig config = small_config();
    const support::UtcTime now = at("2026-10-14T12:00:00.000Z");
    const support::UtcTime never;
    TENDENTIA_CHECK(is_crawl_due(config, std::nullopt, now, never));
    TENDENTIA_CHECK(!is_crawl_due(config, "2026-10-14T09:00:00.001Z", now, never));
    TENDENTIA_CHECK(is_crawl_due(config, "2026-10-14T09:00:00.000Z", now, never));
    TENDENTIA_CHECK(is_crawl_due(config, "読めない時刻", now, never));
    TENDENTIA_CHECK(!is_crawl_due(config, std::nullopt, now, now - 29min));
    TENDENTIA_CHECK(is_crawl_due(config, std::nullopt, now, now - 30min));
    config.is_enabled = false;
    TENDENTIA_CHECK(!is_crawl_due(config, std::nullopt, now, never));
    config.is_enabled = true;
    config.sources = {source("off", "https://off.example/", false)};
    TENDENTIA_CHECK(!is_crawl_due(config, std::nullopt, now, never));
}

TENDENTIA_TEST("受け持つスレッド: 巡回は 1 つずつ。終わる前の頼みは断り、止めると待たずに戻る") {
    Fixture fixture;
    std::latch started(1);
    std::latch may_finish(1);
    auto worker = std::make_unique<CrawlWorker>(
        WorkerOptions{.data_dir = fixture.folder.path(),
                      .make_fetcher = [&](const auto&) -> SourceFetcher {
                          return [&](const auto&, auto, auto) {
                              // 0 より先へは数えられない。2 回目の巡回では数えない
                              if (!started.try_wait()) started.count_down();
                              may_finish.wait();
                              return titles({"A"});
                          };
                      },
                      .report = [](const std::string&) {},
                      .is_scheduled = false});
    auto first = worker->request("b1");
    TENDENTIA_CHECK(first.has_value());
    started.wait();
    TENDENTIA_CHECK(worker->is_busy());
    TENDENTIA_CHECK(!worker->request(std::nullopt).has_value());
    may_finish.count_down();
    TENDENTIA_CHECK(first->get().value().ok_count == 1);
    TENDENTIA_CHECK(!worker->is_busy());

    // a1 の次の a2 は 3 秒待つ。その間に止めても、すぐに終わる
    const auto begun = std::chrono::steady_clock::now();
    auto second = worker->request(std::nullopt);
    TENDENTIA_CHECK(second.has_value());
    while (store::latest_ok_snapshots(fixture.database, "b1", 9).size() < 2)
        std::this_thread::sleep_for(5ms);
    worker->stop();
    TENDENTIA_CHECK(!second->get().has_value());
    // 止めたあとの頼みは、断られるか、待たずに終わる
    if (const auto late = worker->request(std::nullopt)) late->wait();
    worker.reset();
    TENDENTIA_CHECK(std::chrono::steady_clock::now() - begun < 2s);
}

TENDENTIA_TEST("受け持つスレッド: 時刻が来れば自分で巡回し、失敗した取得元を知らせる") {
    Fixture fixture;
    std::promise<std::string> reported;
    CrawlWorker worker({.data_dir = fixture.folder.path(),
                        .make_fetcher = [](const auto&) -> SourceFetcher {
                            return [](const auto&, auto, auto) -> support::Expected<Ranking> {
                                return support::failure("HTTP 500 ");
                            };
                        },
                        .report = [&](const std::string& text) { reported.set_value(text); },
                        .host_gap = 1ms,
                        .first_check = 1ms});
    TENDENTIA_CHECK_TEXT(reported.get_future().get(), "3 source(s) failed: a1, b1, a2");
}
