// Domain: trend-crawler
#include "replica/puller.h"
#include "replica/sync_export.h"
#include "replica/sync_import.h"
#include "store/database.h"
#include "testing.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <portus/event_loop.hpp>
#include <portus/http.hpp>
#include <portus/json.hpp>
#include <portus/text.hpp>

#include <chrono>
#include <cstdint>
#include <future>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::replica;
using portus::Json;

constexpr support::UtcTime kNow =
    std::chrono::sys_days{std::chrono::year{2026} / 10 / 14} + std::chrono::hours(9);

struct Store {
    testing::TempFolder folder;
    lapilli::sqlite::Database database = store::open_database(folder.path());

    std::int64_t crawl(const std::string& source_id, std::initializer_list<const char*> titles,
                       support::UtcTime at = kNow) {
        trend_store::SnapshotRecord record{.source_id = source_id,
                                           .genre = trend::Genre::General,
                                           .fetched_at = support::iso_text(at),
                                           .items = {},
                                           .error = std::nullopt};
        for (const char* title : titles)
            record.items.push_back({.rank = std::ssize(record.items) + 1,
                                    .title = title,
                                    .subtitle = std::nullopt,
                                    .url = std::nullopt,
                                    .metric = std::nullopt});
        return trend_store::record_snapshot(database, record);
    }
    std::int64_t count(const std::string& table) {
        auto query = database.prepare("SELECT COUNT(*) FROM " + table);
        return query.step() ? query.column_int64(0) : -1;
    }
};

Json exported(Store& source, std::int64_t after = 0, int limit = kExportLimit) {
    return Json::parse(export_since(source.database, after, limit).dump()); // 通信を通った形
}

Json with(Json page, const char* name, Json value) {
    page.set(name, std::move(value));
    return page;
}

} // namespace

TENDENTIA_TEST(
    "書き出し: 位置より後の取得と項目を id の順に出し、開いた記録とほかの設定は出さない") {
    Store source;
    source.crawl("google", {"AA", "BB"});
    const std::int64_t second = source.crawl("wiki", {"CC"});
    const std::int64_t third = source.crawl("google", {"DD"});
    trend_store::write_setting(source.database, "trend_crawler.interest", "{}");
    trend_store::write_setting(source.database, "other.secret", "x");

    const Json first = exported(source, 0, 2);
    TENDENTIA_CHECK(first.at("snapshots").items().size() == 2);
    TENDENTIA_CHECK(first.at("items").items().size() == 3);
    TENDENTIA_CHECK_TEXT(
        first.at("settings").dump(),
        R"([{"key":"trend_crawler.config","value":null},{"key":"trend_crawler.interest","value":"{}"}])");
    TENDENTIA_CHECK(first.at("cursor").at("snapshot") == Json(second));
    TENDENTIA_CHECK(first.at("more") == Json(true));

    const Json rest = exported(source, second, 2);
    TENDENTIA_CHECK(rest.at("items").items().size() == 1);
    TENDENTIA_CHECK(rest.at("more") == Json(false));
    const Json none = exported(source, third, 2);
    TENDENTIA_CHECK(none.at("snapshots").items().empty());
    TENDENTIA_CHECK(none.at("cursor").at("snapshot") == Json(third));
}

TENDENTIA_TEST("取り込み: id を保って入れ、2 度入れても増えない。null の設定は消す") {
    Store source;
    source.crawl("google", {"AA", "BB"});
    source.crawl("wiki", {"CC"});
    trend_store::write_setting(source.database, "trend_crawler.interest", "{}");
    Store copy;
    trend_store::write_setting(copy.database, "trend_crawler.config", "old");

    const SyncPage page = read_sync_page(exported(source)).value();
    const AppliedCount first = apply_sync_page(copy.database, page);
    TENDENTIA_CHECK(first.snapshots == 2 && first.items == 3);
    const AppliedCount again = apply_sync_page(copy.database, page);
    TENDENTIA_CHECK(again.snapshots == 0 && again.items == 0);
    TENDENTIA_CHECK(exported(copy) == exported(source));
    TENDENTIA_CHECK(!trend_store::read_setting(copy.database, "trend_crawler.config"));
}

TENDENTIA_TEST("取り込み: 形の違う書き出しは、どこが違うかを言って断る") {
    Store source;
    source.crawl("google", {"AA"});
    const Json page = exported(source);
    const auto refusal = [](const Json& written) {
        const auto read = read_sync_page(written);
        return read ? std::string("通った") : read.error().message;
    };
    const auto one_row = [&](const char* list, const char* name, Json value) {
        const Json row = with(page.at(list).items().front(), name, std::move(value));
        return refusal(with(page, list, Json::array({row})));
    };
    TENDENTIA_CHECK_TEXT(refusal(page), "通った");
    TENDENTIA_CHECK_TEXT(refusal(Json()), "複製の書き出しの形式が違います");
    TENDENTIA_CHECK_TEXT(refusal(with(page, "version", 2)), "複製の書き出しの形式が違います");
    TENDENTIA_CHECK_TEXT(refusal(with(page, "items", 1)), "items が配列ではありません");
    TENDENTIA_CHECK_TEXT(refusal(with(page, "cursor", 1)), "cursor の形が不正です");
    TENDENTIA_CHECK_TEXT(refusal(with(page, "more", 0)), "more の形が不正です");
    TENDENTIA_CHECK_TEXT(one_row("settings", "key", "other.secret"), "settings[0] の形が不正です");
    const std::string broken_snapshot = "snapshots[0] の形が不正です";
    TENDENTIA_CHECK_TEXT(one_row("snapshots", "id", 0), broken_snapshot);
    TENDENTIA_CHECK_TEXT(one_row("snapshots", "ok", 2), broken_snapshot);
    TENDENTIA_CHECK_TEXT(one_row("snapshots", "error", 1), broken_snapshot);
    TENDENTIA_CHECK_TEXT(one_row("snapshots", "source_id", std::string(81, 'a')), broken_snapshot);
    const std::string broken_item = "items[0] の形が不正です";
    TENDENTIA_CHECK_TEXT(one_row("items", "snapshot_id", 9), broken_item);
    TENDENTIA_CHECK_TEXT(one_row("items", "rank", 1.5), broken_item);
    TENDENTIA_CHECK_TEXT(one_row("items", "title", Json()), broken_item);
}

TENDENTIA_TEST("取りに行く: 続きが無くなるまで辿り、次は続きから。保つ日数より古い履歴は消す") {
    Store source;
    for (const char* id : {"s0", "s1", "s2", "s3", "s4"}) source.crawl(id, {"T"});
    source.crawl("old", {"OLD"}, kNow - std::chrono::days(60));
    Store copy;
    std::vector<std::string> asked;
    const PageFetcher fetch = [&](const std::string& url) -> support::Expected<Json> {
        asked.push_back(url);
        const double after = portus::js_number(url.substr(url.find('=') + 1)).value();
        return exported(source, static_cast<std::int64_t>(after), 2);
    };
    const auto pull = [&] {
        return pull_from_upstream(copy.database, "https://hq.example.com", kNow, fetch).value();
    };
    const PullResult first = pull();
    TENDENTIA_CHECK(first.pages == 3 && first.applied.snapshots == 6 && first.applied.items == 6);
    TENDENTIA_CHECK_TEXT(asked.front(), "https://hq.example.com/api/sync/export?after=0");
    TENDENTIA_CHECK(copy.count("trend_snapshots") == 5);

    // 消した "old" が最後の id でも、もう一度は頼まない
    source.crawl("new", {"NEW"});
    asked.clear();
    TENDENTIA_CHECK(pull().applied.snapshots == 1);
    TENDENTIA_CHECK(asked ==
                    std::vector<std::string>{"https://hq.example.com/api/sync/export?after=6"});

    // 進まない位置を返す相手に、頼み続けない
    const auto stuck = pull_from_upstream(copy.database, "https://hq.example.com", kNow,
                                          [&](const std::string&) -> support::Expected<Json> {
                                              return with(exported(source, 0, 2), "cursor",
                                                          Json::object({{"snapshot", 2}}));
                                          });
    TENDENTIA_CHECK(stuck && stuck->pages == 1);
    TENDENTIA_CHECK(local_cursor(copy.database) == 7);
}

TENDENTIA_TEST("取りに行くスレッド: 失敗を知らせて次の回で続け、止めると待たずに終わる") {
    Store source;
    source.crawl("s", {"T"}, support::current_time()); // 古い取得は、写したあとで消される
    bool is_ready = false;                             // サーバーは要求を 1 つずつ受ける
    portus::HttpServerOptions options;
    options.routes.emplace_back("GET", "/api/sync/export", [&](portus::RequestContext&) {
        if (!std::exchange(is_ready, true)) return portus::Reply(503);
        return portus::json(exported(source));
    });
    options.worker_threads = 1;
    portus::LoopThread loop;
    portus::HttpServer http(loop.loop(), std::move(options));
    int port = 0;
    loop.loop().dispatch_sync([&] { port = http.listen(0); });

    Store copy;
    std::promise<void> copied;
    std::string failure;
    {
        const ReplicaPuller puller({.data_dir = copy.folder.path(),
                                    .upstream_url = "http://127.0.0.1:" + std::to_string(port),
                                    .report =
                                        [&](const support::Expected<PullResult>& result) {
                                            if (!result) {
                                                failure = result.error().message;
                                            } else if (result->applied.snapshots > 0) {
                                                copied.set_value();
                                            }
                                        },
                                    .first_pull = std::chrono::milliseconds(0),
                                    .interval = std::chrono::milliseconds(5)});
        TENDENTIA_CHECK(copied.get_future().wait_for(std::chrono::seconds(20)) ==
                        std::future_status::ready);
    }
    TENDENTIA_CHECK_TEXT(failure, "本社の Tendentia が HTTP 503 を返しました");
    TENDENTIA_CHECK(copy.count("trend_items") == 1);
    http.close();
}
