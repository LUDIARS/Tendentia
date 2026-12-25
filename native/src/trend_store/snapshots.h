// Domain: trend-crawler
#pragma once
// 取得の記録 (trend_snapshots と trend_items)。SQL だけを置き、動きの判定は trend::movement
// に任せる
#include "trend/types.h"

#include <lapilli/sqlite.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::trend_store {

struct SnapshotRecord {
    std::string source_id;
    trend::Genre genre = trend::Genre::General;
    std::string fetched_at;
    std::vector<trend::RawItem> items;
    std::optional<std::string> error; // あれば失敗した取得。項目は残さない
};

struct StoredItem {
    trend::RawItem item;
    std::string key;
};

struct StoredSnapshot {
    std::int64_t id = 0;
    std::string fetched_at;
    std::vector<StoredItem> items; // 順位の順
};

struct SnapshotAttempt {
    std::string fetched_at;
    bool is_ok = false;
    std::optional<std::string> error;
};

// 記録の id を返す
std::int64_t record_snapshot(lapilli::sqlite::Database& database, const SnapshotRecord& record);
// 成功した取得を、新しい順に count 件
[[nodiscard]] std::vector<StoredSnapshot> latest_ok_snapshots(lapilli::sqlite::Database& database,
                                                              std::string_view source_id,
                                                              int count);
[[nodiscard]] std::optional<SnapshotAttempt> latest_attempt(lapilli::sqlite::Database& database,
                                                            std::string_view source_id);
// 残っている履歴の中で、キーごとに初めて見えた時刻
[[nodiscard]] std::map<std::string, std::string, std::less<>> first_seen_by_key(
    lapilli::sqlite::Database& database, std::string_view source_id);
[[nodiscard]] std::optional<std::string> last_crawled_at(lapilli::sqlite::Database& database);
// cutoff より古い取得を、項目ごと消す。消した取得の数を返す
std::int64_t prune_snapshots_before(lapilli::sqlite::Database& database, std::string_view cutoff);

} // namespace tendentia::trend_store
