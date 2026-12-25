// Domain: trend-crawler
#include "trend_store/snapshots.h"

#include "trend/trend_key.h"

namespace tendentia::trend_store {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using lapilli::sqlite::Transaction;

StoredItem read_item(const Statement& row) {
    return {.item = {.rank = row.column_int64(0),
                     .title = row.column_text(1),
                     .subtitle = row.column_optional<std::string>(2),
                     .url = row.column_optional<std::string>(3),
                     .metric = row.column_optional<std::string>(4)},
            .key = row.column_text(5)};
}

} // namespace

std::int64_t record_snapshot(Database& database, const SnapshotRecord& record) {
    Transaction transaction(database);
    const std::int64_t id =
        database
            .prepare(
                "INSERT INTO trend_snapshots (source_id, genre, fetched_at, ok, error) "
                "VALUES (?, ?, ?, ?, ?)")
            .bind_all(record.source_id, trend::genre_id(record.genre), record.fetched_at,
                      record.error ? 0 : 1, record.error)
            .run()
            .last_insert_rowid;
    if (!record.error) {
        Statement insert = database.prepare(
            "INSERT INTO trend_items (snapshot_id, rank, title, subtitle, url, metric, item_key) "
            "VALUES (?, ?, ?, ?, ?, ?, ?)");
        for (const trend::RawItem& item : record.items) {
            insert
                .bind_all(id, item.rank, item.title, item.subtitle, item.url, item.metric,
                          trend::trend_key(item.title))
                .run();
        }
    }
    transaction.commit();
    return id;
}

std::vector<StoredSnapshot> latest_ok_snapshots(Database& database, std::string_view source_id,
                                                int count) {
    std::vector<StoredSnapshot> snapshots;
    database
        .prepare(
            "SELECT id, fetched_at FROM trend_snapshots WHERE source_id = ? AND ok = 1 "
            "ORDER BY fetched_at DESC, id DESC LIMIT ?")
        .bind_all(source_id, count)
        .for_each([&](const Statement& row) {
            snapshots.push_back(
                {.id = row.column_int64(0), .fetched_at = row.column_text(1), .items = {}});
        });
    Statement items = database.prepare(
        "SELECT rank, title, subtitle, url, metric, item_key FROM trend_items "
        "WHERE snapshot_id = ? ORDER BY rank");
    for (StoredSnapshot& snapshot : snapshots) {
        items.bind_all(snapshot.id).for_each([&](const Statement& row) {
            snapshot.items.push_back(read_item(row));
        });
    }
    return snapshots;
}

std::optional<SnapshotAttempt> latest_attempt(Database& database, std::string_view source_id) {
    return database
        .prepare(
            "SELECT fetched_at, ok, error FROM trend_snapshots WHERE source_id = ? "
            "ORDER BY fetched_at DESC, id DESC LIMIT 1")
        .bind_all(source_id)
        .first([](const Statement& row) {
            return SnapshotAttempt{.fetched_at = row.column_text(0),
                                   .is_ok = row.column_int64(1) == 1,
                                   .error = row.column_optional<std::string>(2)};
        });
}

std::map<std::string, std::string, std::less<>> first_seen_by_key(Database& database,
                                                                  std::string_view source_id) {
    std::map<std::string, std::string, std::less<>> first_seen;
    database
        .prepare(
            "SELECT i.item_key, MIN(s.fetched_at) FROM trend_items i "
            "JOIN trend_snapshots s ON s.id = i.snapshot_id "
            "WHERE s.source_id = ? AND s.ok = 1 GROUP BY i.item_key")
        .bind_all(source_id)
        .for_each([&](const Statement& row) {
            first_seen.emplace(row.column_text(0), row.column_text(1));
        });
    return first_seen;
}

std::optional<std::string> last_crawled_at(Database& database) {
    return database.prepare("SELECT MAX(fetched_at) FROM trend_snapshots")
        .first([](const Statement& row) { return row.column_optional<std::string>(0); })
        .value_or(std::nullopt);
}

std::int64_t prune_snapshots_before(Database& database, std::string_view cutoff) {
    Transaction transaction(database);
    // 外部キーが切れている接続でも残らないように、項目を先に消す
    database
        .prepare(
            "DELETE FROM trend_items WHERE snapshot_id IN "
            "(SELECT id FROM trend_snapshots WHERE fetched_at < ?)")
        .bind_all(cutoff)
        .run();
    const std::int64_t removed =
        database.prepare("DELETE FROM trend_snapshots WHERE fetched_at < ?")
            .bind_all(cutoff)
            .run()
            .changes;
    transaction.commit();
    return removed;
}

} // namespace tendentia::trend_store
