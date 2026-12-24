// Domain: service-runtime
#include "store/database.h"
#include "store/schema.h"
#include "support/path_text.h"
#include "testing.h"

#include <string>
#include <vector>

namespace {

using lapilli::sqlite::Database;

std::vector<std::string> schema_names(Database& database) {
    std::vector<std::string> names;
    database
        .prepare(
            "SELECT name FROM sqlite_schema WHERE sql IS NOT NULL AND name NOT LIKE 'sqlite_%' "
            "ORDER BY rowid")
        .for_each([&](const auto& row) { names.push_back(row.column_text(0)); });
    return names;
}

std::string pragma(Database& database, const char* sql) {
    return database.prepare(sql)
        .first([](const auto& row) { return row.column_text(0); })
        .value_or("");
}

} // namespace

TENDENTIA_TEST("空のフォルダから、Node 版と同じ順で表と索引を作る") {
    const tendentia::testing::TempFolder folder;
    Database database = tendentia::store::open_database(folder.path() / "data");
    const std::vector<std::string> expected{"app_settings",
                                            "trend_snapshots",
                                            "trend_items",
                                            "trend_clicks",
                                            "user_interest",
                                            "user_clicks",
                                            "idx_trend_clicks_at",
                                            "idx_user_clicks_user",
                                            "idx_user_clicks_at",
                                            "idx_trend_snapshots_source",
                                            "idx_trend_items_snapshot",
                                            "idx_trend_items_key"};
    TENDENTIA_CHECK(schema_names(database) == expected);
    TENDENTIA_CHECK_TEXT(pragma(database, "PRAGMA journal_mode"), "wal");
    TENDENTIA_CHECK_TEXT(pragma(database, "PRAGMA foreign_keys"), "1");
}

TENDENTIA_TEST("今ある DB を開き直しても、行はそのまま残る") {
    const tendentia::testing::TempFolder folder;
    {
        Database database = tendentia::store::open_database(folder.path());
        database.exec("INSERT INTO app_settings (key, value) VALUES ('k', '値')");
    }
    Database database = tendentia::store::open_database(folder.path());
    TENDENTIA_CHECK_TEXT(pragma(database, "SELECT value FROM app_settings WHERE key = 'k'"), "値");
}

TENDENTIA_TEST("取得の記録を消すと、その中の項目も消える") {
    const tendentia::testing::TempFolder folder;
    Database database = tendentia::store::open_database(folder.path());
    database.exec(
        "INSERT INTO trend_snapshots (id, source_id, genre, fetched_at, ok) VALUES (1, 's', 'g', "
        "'2026-01-01', 1);"
        "INSERT INTO trend_items (snapshot_id, rank, title, item_key) VALUES (1, 1, 't', 'k');"
        "DELETE FROM trend_snapshots WHERE id = 1;");
    TENDENTIA_CHECK_TEXT(pragma(database, "SELECT count(*) FROM trend_items"), "0");
}
