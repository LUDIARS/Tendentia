// Domain: trend-crawler
#include "golden.h"
#include "store/database.h"
#include "testing.h"
#include "trend/interest_shape.h"
#include "trend/trend_key.h"
#include "trend/view_json.h"
#include "trend_store/clicks.h"
#include "trend_store/overview.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"
#include "trend_store/tendency.h"

#include <portus/web/text/shape_check.hpp>

namespace {

namespace store = tendentia::trend_store;
namespace trend = tendentia::trend;
using lapilli::sqlite::Database;
using portus::Json;
using portus::web::js::ShapeChecker;
using tendentia::support::UtcTime;
using tendentia::testing::first_difference;

// 興味の度合いは対数から出すので、C++ と Node で最後の桁が違うことがある
constexpr double kLogTolerance = 1e-12;

UtcTime time_of(const Json& text) {
    return tendentia::support::time_from_iso(text.as_string()).value();
}

std::optional<std::string> optional_text(const Json& value) {
    return value.is_null() ? std::nullopt : std::optional(value.as_string());
}

trend::InterestPrefs prefs_of(const Json& written) {
    ShapeChecker check;
    return trend::read_interest_prefs(written, check).value();
}

void record_snapshots(Database& database, const Json& snapshots) {
    for (const Json& written : snapshots.items()) {
        store::SnapshotRecord record{
            .source_id = written.at("sourceId").as_string(),
            .genre = trend::genre_from_id(written.at("genre").as_string()).value(),
            .fetched_at = written.at("fetchedAt").as_string(),
            .items = {},
            .error = optional_text(written.at("error"))};
        for (const Json& item : written.at("items").items()) {
            record.items.push_back({.rank = static_cast<int>(item.at("rank").as_number()),
                                    .title = item.at("title").as_string(),
                                    .subtitle = optional_text(item.at("subtitle")),
                                    .url = optional_text(item.at("url")),
                                    .metric = optional_text(item.at("metric"))});
        }
        store::record_snapshot(database, record);
    }
}

void record_clicks(Database& database, const Json& clicks) {
    for (const Json& written : clicks.items()) {
        const trend::ClickInput click{
            .key = written.at("key").as_string(),
            .genre = trend::genre_from_id(written.at("genre").as_string()).value(),
            .source_id = written.at("sourceId").as_string(),
            .title = optional_text(written.at("title"))};
        const UtcTime at = time_of(written.at("at"));
        if (written.at("user").is_null()) {
            store::record_click(database, click, at);
        } else {
            store::record_user_click(database, written.at("user").as_string(), click, at);
        }
    }
}

struct Filled {
    tendentia::testing::TempFolder folder;
    Database database = tendentia::store::open_database(folder.path());
    Json golden = tendentia::testing::read_golden("trend_store/golden/trend.json");
    UtcTime now = time_of(golden.at("now"));

    Filled() {
        ShapeChecker check;
        store::save_crawler_config(database,
                                   trend::read_crawler_config(golden.at("config"), check).value());
        store::save_interest_prefs(database, prefs_of(golden.at("sitePrefs")));
        store::save_user_prefs(database, "user-1", prefs_of(golden.at("userPrefs")), now);
        record_snapshots(database, golden.at("snapshots"));
        record_clicks(database, golden.at("clicks"));
    }
    [[nodiscard]] const Json& expected(std::string_view name) const {
        return golden.at("expected").at(name);
    }
};

} // namespace

TENDENTIA_TEST("比較キーは、記号、合字、全角、長い題名でも Node 版と同じ") {
    const Json golden = tendentia::testing::read_golden("trend_store/golden/trend.json");
    for (const Json& pair : golden.at("keys").items()) {
        TENDENTIA_CHECK_TEXT(trend::trend_key(pair.items()[0].as_string()),
                             pair.items()[1].as_string());
    }
}

TENDENTIA_TEST("一覧、マップ、傾向: 同じ記録から、Node 版と同じ JSON ができる") {
    Filled filled;
    Database& database = filled.database;
    const trend::Overview overview =
        store::build_overview(database, store::load_crawler_config(database).value());
    TENDENTIA_CHECK_TEXT(first_difference(trend::to_json(overview), filled.expected("overview")),
                         "");
    const trend::TrendMap site = trend::build_trend_map(
        overview, store::load_interest_prefs(database), store::click_stats(database, filled.now));
    TENDENTIA_CHECK_TEXT(
        first_difference(trend::to_json(site), filled.expected("siteMap"), kLogTolerance), "");
    const trend::TrendMap personal =
        trend::build_trend_map(overview, store::load_user_prefs(database, "user-1"),
                               store::user_click_stats(database, "user-1", filled.now));
    TENDENTIA_CHECK_TEXT(
        first_difference(trend::to_json(personal), filled.expected("userMap"), kLogTolerance), "");

    Json tendencies = Json::array();
    for (const char* user : {"user-0", "user-1", "nobody"})
        tendencies.push_back(store::to_json(store::user_tendency(database, user, filled.now)));
    TENDENTIA_CHECK_TEXT(first_difference(tendencies, filled.expected("tendencies")), "");
}

TENDENTIA_TEST("設定: 保存する文字列も、既定と足し方も Node 版と同じ") {
    Filled filled;
    Json settings = Json::array();
    for (const std::string_view key : {store::kConfigKey, store::kInterestKey}) {
        settings.push_back(Json::object(
            {{"key", key}, {"value", store::read_setting(filled.database, key).value()}}));
    }
    TENDENTIA_CHECK_TEXT(first_difference(settings, filled.expected("settings")), "");
    TENDENTIA_CHECK_TEXT(first_difference(trend::to_json(trend::default_crawler_config()),
                                          filled.expected("defaults")),
                         "");
    Json old = filled.golden.at("config");
    old.set("defaultsVersion", 2);
    store::write_setting(filled.database, store::kConfigKey, old.dump());
    TENDENTIA_CHECK_TEXT(
        first_difference(trend::to_json(store::load_crawler_config(filled.database).value()),
                         filled.expected("upgraded")),
        "");
}

TENDENTIA_TEST("壊れた設定: 巡回の設定は知らせ、興味の設定は既定として扱う") {
    const tendentia::testing::TempFolder folder;
    Database database = tendentia::store::open_database(folder.path());
    TENDENTIA_CHECK(store::load_crawler_config(database).value() ==
                    trend::default_crawler_config());
    store::write_setting(database, store::kConfigKey, "{");
    TENDENTIA_CHECK_TEXT(store::load_crawler_config(database).error().message,
                         "trend_crawler.config is not valid JSON");
    store::write_setting(database, store::kConfigKey, "{}");
    TENDENTIA_CHECK(store::load_crawler_config(database).error().message.starts_with(
        "trend_crawler.config is invalid: ["));
    store::write_setting(database, store::kInterestKey, R"({"genreWeights":{"none":1}})");
    TENDENTIA_CHECK(store::load_interest_prefs(database) == trend::InterestPrefs{});
}

TENDENTIA_TEST("古い記録だけを消す") {
    Filled filled;
    Database& database = filled.database;
    const std::string cutoff = tendentia::support::iso_text(filled.now - std::chrono::hours(4));
    TENDENTIA_CHECK(store::prune_snapshots_before(database, cutoff) > 0);
    TENDENTIA_CHECK(store::prune_snapshots_before(database, cutoff) == 0);
    TENDENTIA_CHECK(store::latest_ok_snapshots(database, "general-a", 9).size() == 2);
    const auto count = [&](const char* sql) {
        return database.prepare(sql).first([](const auto& row) { return row.column_int64(0); });
    };
    TENDENTIA_CHECK(count("SELECT count(*) FROM trend_items WHERE snapshot_id NOT IN "
                          "(SELECT id FROM trend_snapshots)") == 0);

    const std::string all = tendentia::support::iso_text(filled.now + std::chrono::hours(1));
    TENDENTIA_CHECK(store::prune_clicks_before(database, all) +
                        store::prune_user_clicks_before(database, all) ==
                    std::ssize(filled.golden.at("clicks").items()));
}

TENDENTIA_TEST("週の始まりは月曜 (UTC)") {
    const auto week_of = [](const char* text) {
        return tendentia::support::iso_date(store::week_start_of(time_of(Json(text))));
    };
    TENDENTIA_CHECK_TEXT(week_of("2026-10-14T09:00:00.000Z"), "2026-10-12");
    TENDENTIA_CHECK_TEXT(week_of("2026-10-12T00:00:00.000Z"), "2026-10-12");
    TENDENTIA_CHECK_TEXT(week_of("2026-10-11T23:59:59.000Z"), "2026-10-05");
}
