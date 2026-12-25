// Domain: trend-crawler
#include "replica/sync_import.h"

#include "replica/sync_export.h"
#include "trend_store/settings.h"

#include <portus/text.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <string_view>
#include <utility>

namespace tendentia::replica {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using lapilli::sqlite::Transaction;
using portus::Json;
using trend_store::ItemRow;
using trend_store::SnapshotRow;

constexpr std::string_view kCursorKey = "trend_replica.cursor";
constexpr double kMaxSafeInteger = 9'007'199'254'740'991;

SyncSetting read_setting(support::JsonRowReader& row) {
    constexpr std::size_t kMaxKey = 200;
    constexpr std::size_t kMaxValue = 10'000'000;
    std::string key = row.text("key", kMaxKey);
    row.require(std::ranges::contains(kSharedSettings, key));
    return {.key = std::move(key), .value = row.nullable_text("value", kMaxValue)};
}

} // namespace

support::Expected<SyncPage> read_sync_page(const Json& written) {
    if (!written.is_object() || written.at("version") != Json(1))
        return support::failure("複製の書き出しの形式が違います");
    SyncPage page;
    auto snapshots =
        support::read_json_rows<SnapshotRow>(written, "snapshots", trend_store::read_snapshot_row);
    if (!snapshots) return support::Unexpected(snapshots.error());
    page.snapshots = std::move(snapshots).value();

    std::set<std::int64_t> ids;
    for (const SnapshotRow& snapshot : page.snapshots) ids.insert(snapshot.id);
    auto items = support::read_json_rows<ItemRow>(
        written, "items",
        [&](support::JsonRowReader& row) { return trend_store::read_item_row(row, ids); });
    if (!items) return support::Unexpected(items.error());
    page.items = std::move(items).value();

    auto settings = support::read_json_rows<SyncSetting>(written, "settings", read_setting);
    if (!settings) return support::Unexpected(settings.error());
    page.settings = std::move(settings).value();

    support::JsonRowReader cursor(written.at("cursor"));
    page.cursor = cursor.integer("snapshot");
    if (!cursor.is_valid()) return support::failure("cursor の形が不正です");
    if (!written.at("more").is_bool()) return support::failure("more の形が不正です");
    page.has_more = written.at("more").as_bool();
    return page;
}

AppliedCount apply_sync_page(Database& database, const SyncPage& page) {
    Transaction transaction(database);
    AppliedCount applied;
    std::set<std::int64_t> added;
    trend_store::SnapshotWriter snapshots(database);
    for (const SnapshotRow& snapshot : page.snapshots) {
        if (snapshots.write(snapshot)) added.insert(snapshot.id);
    }
    applied.snapshots = std::ssize(added);

    trend_store::ItemWriter items(database);
    for (const ItemRow& item : page.items) {
        if (!added.contains(item.snapshot_id)) continue; // もう入っている取得の項目
        items.write(item);
        ++applied.items;
    }
    for (const SyncSetting& setting : page.settings) {
        if (setting.value) {
            trend_store::write_setting(database, setting.key, *setting.value);
        } else {
            database.prepare("DELETE FROM app_settings WHERE key = ?").bind_all(setting.key).run();
        }
    }
    transaction.commit();
    return applied;
}

std::int64_t local_cursor(Database& database) {
    Statement query = database.prepare("SELECT COALESCE(MAX(id), 0) FROM trend_snapshots");
    const std::int64_t newest = query.step() ? query.column_int64(0) : 0;
    const std::optional<std::string> saved = trend_store::read_setting(database, kCursorKey);
    const double number = saved ? portus::js_number(*saved).value_or(0) : 0;
    const bool is_position =
        number > 0 && number <= kMaxSafeInteger && std::trunc(number) == number;
    return std::max(newest, is_position ? static_cast<std::int64_t>(number) : 0);
}

void save_local_cursor(Database& database, std::int64_t snapshot) {
    trend_store::write_setting(database, kCursorKey, std::to_string(snapshot));
}

} // namespace tendentia::replica
