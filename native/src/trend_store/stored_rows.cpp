// Domain: trend-crawler
#include "trend_store/stored_rows.h"

#include <cstddef>

namespace tendentia::trend_store {

SnapshotRow read_snapshot_row(support::JsonRowReader& row) {
    constexpr std::size_t kMaxSourceId = 80;
    constexpr std::size_t kMaxGenre = 40;
    constexpr std::size_t kMaxTime = 64;
    constexpr std::size_t kMaxError = 2'000;
    const std::int64_t ok = row.integer("ok");
    row.require(ok <= 1);
    return {.id = row.integer("id", 1),
            .source_id = row.text("source_id", kMaxSourceId),
            .genre = row.text("genre", kMaxGenre),
            .fetched_at = row.text("fetched_at", kMaxTime),
            .is_ok = ok == 1,
            .error = row.nullable_text("error", kMaxError)};
}

ItemRow read_item_row(support::JsonRowReader& row, const std::set<std::int64_t>& snapshot_ids) {
    constexpr std::size_t kMaxTitle = 1'000;
    constexpr std::size_t kMaxUrl = 4'000;
    constexpr std::size_t kMaxMetric = 200;
    constexpr std::size_t kMaxKey = 400;
    const std::int64_t snapshot_id = row.integer("snapshot_id");
    row.require(snapshot_ids.contains(snapshot_id));
    return {.snapshot_id = snapshot_id,
            .rank = row.integer("rank"),
            .title = row.text("title", kMaxTitle),
            .subtitle = row.nullable_text("subtitle", kMaxTitle),
            .url = row.nullable_text("url", kMaxUrl),
            .metric = row.nullable_text("metric", kMaxMetric),
            .key = row.text("item_key", kMaxKey)};
}

SnapshotWriter::SnapshotWriter(lapilli::sqlite::Database& database)
    : insert_(database.prepare(
          "INSERT OR IGNORE INTO trend_snapshots (id, source_id, genre, fetched_at, ok, error) "
          "VALUES (?, ?, ?, ?, ?, ?)")) {}

bool SnapshotWriter::write(const SnapshotRow& row) {
    return insert_
               .bind_all(row.id, row.source_id, row.genre, row.fetched_at, row.is_ok ? 1 : 0,
                         row.error)
               .run()
               .changes > 0;
}

ItemWriter::ItemWriter(lapilli::sqlite::Database& database)
    : insert_(database.prepare(
          "INSERT INTO trend_items (snapshot_id, rank, title, subtitle, url, metric, item_key) "
          "VALUES (?, ?, ?, ?, ?, ?, ?)")) {}

void ItemWriter::write(const ItemRow& row) {
    insert_
        .bind_all(row.snapshot_id, row.rank, row.title, row.subtitle, row.url, row.metric, row.key)
        .run();
}

} // namespace tendentia::trend_store
