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

constexpr std::string_view kCursorKey = "trend_replica.cursor";
constexpr double kMaxSafeInteger = 9'007'199'254'740'991;

// 1 行の項目を読み、1 つでも形が違えば is_valid() が false になる
class RowReader {
public:
    explicit RowReader(const Json& row) : row_(row), is_valid_(row.is_object()) {}

    std::int64_t integer(const char* name, std::int64_t min = 0) {
        const Json& value = row_.at(name);
        const double number = value.is_number() ? value.as_number() : -1;
        if (!require(number >= static_cast<double>(min) && number <= kMaxSafeInteger &&
                     std::trunc(number) == number))
            return 0;
        return static_cast<std::int64_t>(number);
    }
    // 長さは、Node 版と同じく UTF-16 で数える
    std::string text(const char* name, std::size_t max_length) {
        const Json& value = row_.at(name);
        if (!require(value.is_string() && portus::utf16_length(value.as_string()) <= max_length))
            return {};
        return value.as_string();
    }
    std::optional<std::string> nullable_text(const char* name, std::size_t max_length) {
        const Json* const value = row_.find(name);
        if (value != nullptr && value->is_null()) return std::nullopt;
        return text(name, max_length);
    }
    bool require(bool condition) {
        is_valid_ = is_valid_ && condition;
        return condition;
    }
    [[nodiscard]] bool is_valid() const { return is_valid_; }

private:
    const Json& row_;
    bool is_valid_;
};

template <class Row, class Read>
support::Expected<std::vector<Row>> read_rows(const Json& written, const char* name, Read read) {
    const Json& rows = written.at(name);
    if (!rows.is_array()) return support::failure(std::string(name) + " が配列ではありません");
    std::vector<Row> result;
    result.reserve(rows.items().size());
    for (const Json& written_row : rows.items()) {
        RowReader reader(written_row);
        Row row = read(reader);
        if (!reader.is_valid()) {
            return support::failure(std::string(name) + "[" + std::to_string(result.size()) +
                                    "] の形が不正です");
        }
        result.push_back(std::move(row));
    }
    return result;
}

SyncSnapshot read_snapshot(RowReader& row) {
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

SyncItem read_item(RowReader& row, const std::set<std::int64_t>& snapshot_ids) {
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

SyncSetting read_setting(RowReader& row) {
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
    auto snapshots = read_rows<SyncSnapshot>(written, "snapshots", read_snapshot);
    if (!snapshots) return support::Unexpected(snapshots.error());
    page.snapshots = std::move(snapshots).value();

    std::set<std::int64_t> ids;
    for (const SyncSnapshot& snapshot : page.snapshots) ids.insert(snapshot.id);
    auto items =
        read_rows<SyncItem>(written, "items", [&](RowReader& row) { return read_item(row, ids); });
    if (!items) return support::Unexpected(items.error());
    page.items = std::move(items).value();

    auto settings = read_rows<SyncSetting>(written, "settings", read_setting);
    if (!settings) return support::Unexpected(settings.error());
    page.settings = std::move(settings).value();

    RowReader cursor(written.at("cursor"));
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
    Statement insert_snapshot = database.prepare(
        "INSERT OR IGNORE INTO trend_snapshots (id, source_id, genre, fetched_at, ok, error) "
        "VALUES (?, ?, ?, ?, ?, ?)");
    for (const SyncSnapshot& snapshot : page.snapshots) {
        const bool is_new =
            insert_snapshot
                .bind_all(snapshot.id, snapshot.source_id, snapshot.genre, snapshot.fetched_at,
                          snapshot.is_ok ? 1 : 0, snapshot.error)
                .run()
                .changes > 0;
        if (is_new) added.insert(snapshot.id);
    }
    applied.snapshots = std::ssize(added);

    Statement insert_item = database.prepare(
        "INSERT INTO trend_items (snapshot_id, rank, title, subtitle, url, metric, item_key) "
        "VALUES (?, ?, ?, ?, ?, ?, ?)");
    for (const SyncItem& item : page.items) {
        if (!added.contains(item.snapshot_id)) continue; // もう入っている取得の項目
        insert_item
            .bind_all(item.snapshot_id, item.rank, item.title, item.subtitle, item.url, item.metric,
                      item.key)
            .run();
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
