// Domain: trend-crawler
#include "replica/sync_export.h"

#include "trend_store/settings.h"

#include <optional>
#include <string>
#include <utility>

namespace tendentia::replica {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using lapilli::sqlite::Transaction;
using portus::Json;

Json text_or_null(const std::optional<std::string>& text) { return text ? Json(*text) : Json(); }

Json read_snapshot(const Statement& row) {
    return Json::object({{"id", row.column_int64(0)},
                         {"source_id", row.column_text(1)},
                         {"genre", row.column_text(2)},
                         {"fetched_at", row.column_text(3)},
                         {"ok", row.column_int64(4)},
                         {"error", text_or_null(row.column_optional<std::string>(5))}});
}

Json read_item(const Statement& row) {
    return Json::object({{"snapshot_id", row.column_int64(0)},
                         {"rank", row.column_int64(1)},
                         {"title", row.column_text(2)},
                         {"subtitle", text_or_null(row.column_optional<std::string>(3))},
                         {"url", text_or_null(row.column_optional<std::string>(4))},
                         {"metric", text_or_null(row.column_optional<std::string>(5))},
                         {"item_key", row.column_text(6)}});
}

} // namespace

Json export_since(Database& database, std::int64_t after_snapshot, int limit) {
    // 取得と項目を読む間に、巡回が古い取得を消しても食い違わないように、同じ時点を読む
    Transaction reading(database, lapilli::sqlite::TransactionMode::deferred);
    Json::Array snapshots;
    bool has_more = false;
    std::int64_t cursor = after_snapshot;
    database
        .prepare(
            "SELECT id, source_id, genre, fetched_at, ok, error FROM trend_snapshots "
            "WHERE id > ? ORDER BY id LIMIT ?")
        .bind_all(after_snapshot, limit + 1)
        .for_each([&](const Statement& row) {
            if (std::cmp_equal(snapshots.size(), limit)) {
                has_more = true;
                return;
            }
            cursor = row.column_int64(0);
            snapshots.push_back(read_snapshot(row));
        });

    Json::Array items;
    database
        .prepare(
            "SELECT snapshot_id, rank, title, subtitle, url, metric, item_key FROM trend_items "
            "WHERE snapshot_id > ? AND snapshot_id <= ? ORDER BY snapshot_id, rank")
        .bind_all(after_snapshot, cursor)
        .for_each([&](const Statement& row) { items.push_back(read_item(row)); });

    Json::Array settings;
    for (const std::string_view key : kSharedSettings) {
        settings.push_back(
            Json::object({{"key", std::string(key)},
                          {"value", text_or_null(trend_store::read_setting(database, key))}}));
    }
    return Json::object({{"version", 1},
                         {"snapshots", std::move(snapshots)},
                         {"items", std::move(items)},
                         {"settings", std::move(settings)},
                         {"cursor", Json::object({{"snapshot", cursor}})},
                         {"more", has_more}});
}

} // namespace tendentia::replica
