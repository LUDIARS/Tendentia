// Domain: service-runtime
#pragma once
// データの移行ファイル (1 つの JSON) の形。正本は spec/feature/data-migration.md の「移行形式」
//   Node 版 (scripts/site/data-bundle.mjs) と、互いのファイルを読める
#include "support/expected.h"
#include "support/utc_time.h"
#include "trend_store/stored_rows.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::transfer {

// 30 日分の履歴でも数十 MB。これを超えるものは、書かないし受け付けない
inline constexpr std::size_t kMaxBundleBytes = std::size_t{512} * 1024 * 1024;

struct SettingRow {
    std::string key;
    std::optional<std::string> value;
};

struct ClickRow {
    std::string item_key;
    std::string genre;
    std::string source_id;
    std::string clicked_at;
};

struct UserInterestRow {
    std::string user_id;
    std::string value;
    std::string updated_at;
};

struct UserClickRow {
    std::string user_id;
    std::optional<std::string> title;
    ClickRow click;
};

struct DataBundle {
    std::vector<SettingRow> settings; // trend_crawler.* だけ
    std::vector<trend_store::SnapshotRow> snapshots;
    std::vector<trend_store::ItemRow> items;
    std::vector<ClickRow> clicks;
    std::vector<UserInterestRow> user_interests; // 版 1 のファイルには無い
    std::vector<UserClickRow> user_clicks;       // 版 1 のファイルには無い
};

struct BundleCounts {
    std::size_t settings = 0;
    std::size_t snapshots = 0;
    std::size_t items = 0;
    std::size_t clicks = 0;
    std::size_t user_clicks = 0;
};

struct BundleText {
    std::string text;
    BundleCounts counts;
};

// 所有サービス、形式、版と、各行の形を確かめる。知らない項目は受け付けない
[[nodiscard]] support::Expected<DataBundle> read_bundle(const portus::Json& written);

// database の行を、移行ファイルの文字列にする。database が nullptr (まだ無い)
// なら、どの表も空にする
//   表が無いときも空にする。上限を超えたら失敗
[[nodiscard]] support::Expected<BundleText> write_bundle(lapilli::sqlite::Database* database,
                                                         support::UtcTime exported_at);

// 1 つのトランザクションで入れる。トレンドのデータがもうあれば、何も書かずに失敗
[[nodiscard]] support::Expected<BundleCounts> import_bundle(lapilli::sqlite::Database& database,
                                                            const DataBundle& bundle);

} // namespace tendentia::transfer
