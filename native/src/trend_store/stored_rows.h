// Domain: trend-crawler
#pragma once
// trend_snapshots と trend_items の行を、そのまま運ぶための形。写しと、データの移行で使う
#include "support/json_row.h"

#include <lapilli/sqlite.hpp>

#include <cstdint>
#include <optional>
#include <set>
#include <string>

namespace tendentia::trend_store {

struct SnapshotRow {
    std::int64_t id = 0;
    std::string source_id;
    std::string genre; // 知らないジャンルも、運ぶだけなので通す
    std::string fetched_at;
    bool is_ok = false;
    std::optional<std::string> error;
};

struct ItemRow {
    std::int64_t snapshot_id = 0;
    std::int64_t rank = 0;
    std::string title;
    std::optional<std::string> subtitle;
    std::optional<std::string> url;
    std::optional<std::string> metric;
    std::string key;
};

[[nodiscard]] SnapshotRow read_snapshot_row(support::JsonRowReader& row);
// snapshot_ids に無い取得を指す項目は、形が違うものとして扱う
[[nodiscard]] ItemRow read_item_row(support::JsonRowReader& row,
                                    const std::set<std::int64_t>& snapshot_ids);

// 行を入れる文。同じ id の取得がもうあれば、SnapshotWriter は何もせずに false を返す
class SnapshotWriter {
public:
    explicit SnapshotWriter(lapilli::sqlite::Database& database);
    bool write(const SnapshotRow& row);

private:
    lapilli::sqlite::Statement insert_;
};

class ItemWriter {
public:
    explicit ItemWriter(lapilli::sqlite::Database& database);
    void write(const ItemRow& row);

private:
    lapilli::sqlite::Statement insert_;
};

} // namespace tendentia::trend_store
