// Domain: trend-crawler
#pragma once
// viewer 側: collector の書き出しを確かめてから、自分の DB へ入れる
#include "support/expected.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::replica {

struct SyncSnapshot {
    std::int64_t id = 0;
    std::string source_id;
    std::string genre; // 知らないジャンルも、写すだけなので通す
    std::string fetched_at;
    bool is_ok = false;
    std::optional<std::string> error;
};

struct SyncItem {
    std::int64_t snapshot_id = 0;
    std::int64_t rank = 0;
    std::string title;
    std::optional<std::string> subtitle;
    std::optional<std::string> url;
    std::optional<std::string> metric;
    std::string key;
};

struct SyncSetting {
    std::string key;
    std::optional<std::string> value; // nullopt なら消す (collector が既定に戻した)
};

struct SyncPage {
    std::vector<SyncSnapshot> snapshots;
    std::vector<SyncItem> items;
    std::vector<SyncSetting> settings;
    std::int64_t cursor = 0;
    bool has_more = false;
};

// 外からの応答なので、形と長さを確かめる
[[nodiscard]] support::Expected<SyncPage> read_sync_page(const portus::Json& written);

struct AppliedCount {
    std::int64_t snapshots = 0;
    std::int64_t items = 0;
};
// 1 ページを 1 つのトランザクションで入れる。もうある id は飛ばすので、2 度入れても増えない
AppliedCount apply_sync_page(lapilli::sqlite::Database& database, const SyncPage& page);

// 次に頼む位置。古い履歴を消しても戻らないように、取り込んだ位置も覚えておく
[[nodiscard]] std::int64_t local_cursor(lapilli::sqlite::Database& database);
void save_local_cursor(lapilli::sqlite::Database& database, std::int64_t snapshot);

} // namespace tendentia::replica
