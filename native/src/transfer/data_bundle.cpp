// Domain: service-runtime
#include "transfer/data_bundle.h"

#include "support/json_row.h"

#include <portus/text.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <set>
#include <span>
#include <string_view>
#include <utility>

namespace tendentia::transfer {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using lapilli::sqlite::Transaction;
using portus::Json;
using support::JsonRowReader;

constexpr std::string_view kService = "tendentia";
constexpr std::string_view kFormat = "tendentia-data";
constexpr int kVersion = 2;
constexpr int kVersionWithoutUsers = 1;
constexpr std::string_view kSettingsPrefix = "trend_crawler.";

constexpr std::size_t kMaxTime = 64;
constexpr std::size_t kMaxUserId = 200;

// ---- 書き出し ----

struct SectionView {
    std::string_view name; // data の中の名前
    std::string_view table;
    std::span<const std::string_view> columns;
    std::string_view rest; // WHERE と ORDER BY
};

constexpr std::array<std::string_view, 2> kSettingColumns{"key", "value"};
constexpr std::array<std::string_view, 6> kSnapshotColumns{"id",         "source_id", "genre",
                                                           "fetched_at", "ok",        "error"};
constexpr std::array<std::string_view, 7> kItemColumns{
    "snapshot_id", "rank", "title", "subtitle", "url", "metric", "item_key"};
constexpr std::array<std::string_view, 4> kClickColumns{"item_key", "genre", "source_id",
                                                        "clicked_at"};
constexpr std::array<std::string_view, 3> kInterestColumns{"user_id", "value", "updated_at"};
constexpr std::array<std::string_view, 6> kUserClickColumns{"user_id", "item_key",  "title",
                                                            "genre",   "source_id", "clicked_at"};
constexpr SectionView kSettings{.name = "settings",
                                .table = "app_settings",
                                .columns = kSettingColumns,
                                .rest = "WHERE key LIKE 'trend_crawler.%' ORDER BY key"};
constexpr SectionView kSnapshots{.name = "snapshots",
                                 .table = "trend_snapshots",
                                 .columns = kSnapshotColumns,
                                 .rest = "ORDER BY id"};
constexpr SectionView kItems{
    .name = "items", .table = "trend_items", .columns = kItemColumns, .rest = "ORDER BY id"};
constexpr SectionView kClicks{
    .name = "clicks", .table = "trend_clicks", .columns = kClickColumns, .rest = "ORDER BY id"};
constexpr SectionView kUserInterests{.name = "userInterests",
                                     .table = "user_interest",
                                     .columns = kInterestColumns,
                                     .rest = "ORDER BY user_id"};
constexpr SectionView kUserClicks{.name = "userClicks",
                                  .table = "user_clicks",
                                  .columns = kUserClickColumns,
                                  .rest = "ORDER BY id"};

bool has_table(Database& database, std::string_view name) {
    return database.prepare("SELECT 1 FROM sqlite_schema WHERE type = 'table' AND name = ?")
        .bind_all(name)
        .step();
}

std::string column_json(const Statement& row, int column) {
    using enum lapilli::sqlite::ColumnType;
    switch (row.column_type(column)) {
        case null: return "null";
        case integer: return std::to_string(row.column_int64(column));
        case real: return Json(row.column_double(column)).dump();
        // blob は、この表のどの列にも書かない。あれば文字列として出し、読む側の検査に任せる
        case text:
        case blob: break;
    }
    return portus::json_quote(portus::utf8_decode_lossy(row.column_text(column), false));
}

class BundleWriter {
public:
    BundleWriter(Database* database, support::UtcTime exported_at) : database_(database) {
        text_ = "{\"service\":\"" + std::string(kService) + "\",\"format\":\"" +
                std::string(kFormat) + "\",\"version\":" + std::to_string(kVersion) +
                ",\"persistentData\":true,\"exportedAt\":" +
                portus::json_quote(support::iso_text(exported_at)) + ",\"data\":{";
    }

    // 行の数を返す
    std::size_t write(const SectionView& section) {
        if (text_.back() != '{') text_ += ',';
        text_ += '"' + std::string(section.name) + "\":[";
        std::size_t count = 0;
        if (database_ != nullptr && has_table(*database_, section.table)) {
            Statement rows = database_->prepare(query(section));
            while (!is_too_large() && rows.step()) {
                text_ += count == 0 ? "{" : ",{";
                write_row(section, rows);
                text_ += '}';
                ++count;
            }
        }
        text_ += ']';
        return count;
    }

    [[nodiscard]] bool is_too_large() const { return text_.size() > kMaxBundleBytes; }
    [[nodiscard]] std::string finish() && {
        text_ += "}}\n";
        return std::move(text_);
    }

private:
    static std::string query(const SectionView& section) {
        std::string sql = "SELECT ";
        for (const std::string_view& column : section.columns) {
            if (&column != section.columns.data()) sql += ", ";
            sql += column;
        }
        return sql + " FROM " + std::string(section.table) + " " + std::string(section.rest);
    }
    void write_row(const SectionView& section, const Statement& row) {
        int column = 0;
        for (const std::string_view& name : section.columns) {
            if (column > 0) text_ += ',';
            text_ += '"' + std::string(name) + "\":";
            text_ += column_json(row, column++);
        }
    }

    Database* database_;
    std::string text_;
};

// ---- 読み込み ----

bool has_only(const Json& object, std::initializer_list<const char*> names) {
    return object.is_object() && object.members().size() == names.size() &&
           std::ranges::all_of(names,
                               [&](const char* name) { return object.find(name) != nullptr; });
}

std::string required_text(JsonRowReader& row, const char* name, std::size_t max_length) {
    std::string text = row.text(name, max_length);
    row.require(!text.empty());
    return text;
}

SettingRow read_setting(JsonRowReader& row) {
    constexpr std::size_t kMaxKey = 200;
    constexpr std::size_t kMaxValue = 10'000'000;
    std::string key = row.text("key", kMaxKey);
    row.require(key.starts_with(kSettingsPrefix));
    return {.key = std::move(key), .value = row.nullable_text("value", kMaxValue)};
}

ClickRow read_click(JsonRowReader& row) {
    constexpr std::size_t kMaxKey = 400;
    constexpr std::size_t kMaxGenre = 40;
    constexpr std::size_t kMaxSourceId = 80;
    return {.item_key = row.text("item_key", kMaxKey),
            .genre = row.text("genre", kMaxGenre),
            .source_id = row.text("source_id", kMaxSourceId),
            .clicked_at = row.text("clicked_at", kMaxTime)};
}

UserInterestRow read_user_interest(JsonRowReader& row) {
    constexpr std::size_t kMaxValue = 1'000'000;
    return {.user_id = required_text(row, "user_id", kMaxUserId),
            .value = row.text("value", kMaxValue),
            .updated_at = row.text("updated_at", kMaxTime)};
}

UserClickRow read_user_click(JsonRowReader& row) {
    constexpr std::size_t kMaxTitle = 1'000;
    return {.user_id = required_text(row, "user_id", kMaxUserId),
            .title = row.nullable_text("title", kMaxTitle),
            .click = read_click(row)};
}

// rows の project(row) に、同じ値が 2 つ以上あるか
template <class Row, class Project>
bool has_duplicates(const std::vector<Row>& rows, Project project) {
    std::set<std::remove_cvref_t<std::invoke_result_t<Project, const Row&>>> seen;
    return !std::ranges::all_of(
        rows, [&](const Row& row) { return seen.insert(std::invoke(project, row)).second; });
}

// 表紙を確かめ、版を返す
support::Expected<int> read_header(const Json& written) {
    if (!written.is_object()) return support::failure("data bundle is not a JSON object");
    if (written.at("service") != Json(kService)) {
        const Json& service = written.at("service");
        return support::failure("data bundle belongs to '" +
                                (service.is_string() ? service.as_string() : service.dump()) +
                                "', not " + std::string(kService));
    }
    const Json& version = written.at("version");
    if (written.at("format") != Json(kFormat) ||
        (version != Json(kVersion) && version != Json(kVersionWithoutUsers)))
        return support::failure("unsupported data bundle format or version");
    JsonRowReader header(written);
    (void)header.text("exportedAt", kMaxTime);
    if (!header.is_valid() || written.at("persistentData") != Json(true) ||
        !written.at("data").is_object())
        return support::failure("data bundle header is invalid");
    if (!has_only(written,
                  {"data", "exportedAt", "format", "persistentData", "service", "version"}))
        return support::failure("data bundle has unexpected fields");
    return version == Json(kVersion) ? kVersion : kVersionWithoutUsers;
}

std::optional<support::Unexpected> read_trend_rows(const Json& data, DataBundle& bundle) {
    auto settings = support::read_json_rows<SettingRow>(data, "settings", read_setting);
    if (!settings) return support::Unexpected(settings.error());
    bundle.settings = std::move(settings).value();

    auto snapshots = support::read_json_rows<trend_store::SnapshotRow>(
        data, "snapshots", trend_store::read_snapshot_row);
    if (!snapshots) return support::Unexpected(snapshots.error());
    bundle.snapshots = std::move(snapshots).value();
    std::set<std::int64_t> ids;
    for (const trend_store::SnapshotRow& snapshot : bundle.snapshots) ids.insert(snapshot.id);
    if (ids.size() != bundle.snapshots.size())
        return support::failure("data.snapshots has duplicate ids");

    auto items = support::read_json_rows<trend_store::ItemRow>(
        data, "items", [&](JsonRowReader& row) { return trend_store::read_item_row(row, ids); });
    if (!items) return support::Unexpected(items.error());
    bundle.items = std::move(items).value();

    auto clicks = support::read_json_rows<ClickRow>(data, "clicks", read_click);
    if (!clicks) return support::Unexpected(clicks.error());
    bundle.clicks = std::move(clicks).value();
    return std::nullopt;
}

std::optional<support::Unexpected> read_user_rows(const Json& data, DataBundle& bundle) {
    auto interests =
        support::read_json_rows<UserInterestRow>(data, "userInterests", read_user_interest);
    if (!interests) return support::Unexpected(interests.error());
    bundle.user_interests = std::move(interests).value();
    if (has_duplicates(bundle.user_interests, &UserInterestRow::user_id))
        return support::failure("data.userInterests has duplicate users");

    auto clicks = support::read_json_rows<UserClickRow>(data, "userClicks", read_user_click);
    if (!clicks) return support::Unexpected(clicks.error());
    bundle.user_clicks = std::move(clicks).value();
    return std::nullopt;
}

// ---- 取り込み ----

bool has_existing_data(Database& database) {
    return database
        .prepare(
            "SELECT 1 WHERE EXISTS (SELECT 1 FROM trend_snapshots) "
            "OR EXISTS (SELECT 1 FROM trend_clicks) OR EXISTS (SELECT 1 FROM user_clicks) "
            "OR EXISTS (SELECT 1 FROM user_interest) "
            "OR EXISTS (SELECT 1 FROM app_settings WHERE key LIKE 'trend_crawler.%')")
        .step();
}

void insert_rows(Database& database, const DataBundle& bundle) {
    Statement setting = database.prepare("INSERT INTO app_settings (key, value) VALUES (?, ?)");
    for (const SettingRow& row : bundle.settings) setting.bind_all(row.key, row.value).run();

    trend_store::SnapshotWriter snapshots(database);
    for (const trend_store::SnapshotRow& row : bundle.snapshots) snapshots.write(row);
    trend_store::ItemWriter items(database);
    for (const trend_store::ItemRow& row : bundle.items) items.write(row);

    Statement click = database.prepare(
        "INSERT INTO trend_clicks (item_key, genre, source_id, clicked_at) VALUES (?, ?, ?, ?)");
    for (const ClickRow& row : bundle.clicks)
        click.bind_all(row.item_key, row.genre, row.source_id, row.clicked_at).run();

    Statement interest =
        database.prepare("INSERT INTO user_interest (user_id, value, updated_at) VALUES (?, ?, ?)");
    for (const UserInterestRow& row : bundle.user_interests)
        interest.bind_all(row.user_id, row.value, row.updated_at).run();

    Statement user_click = database.prepare(
        "INSERT INTO user_clicks (user_id, item_key, title, genre, source_id, clicked_at) "
        "VALUES (?, ?, ?, ?, ?, ?)");
    for (const UserClickRow& row : bundle.user_clicks) {
        user_click
            .bind_all(row.user_id, row.click.item_key, row.title, row.click.genre,
                      row.click.source_id, row.click.clicked_at)
            .run();
    }
}

} // namespace

support::Expected<DataBundle> read_bundle(const Json& written) {
    const support::Expected<int> version = read_header(written);
    if (!version) return support::Unexpected(version.error());
    const Json& data = written.at("data");
    const bool has_users = *version == kVersion;
    if (!(has_users ? has_only(data, {"clicks", "items", "settings", "snapshots", "userClicks",
                                      "userInterests"})
                    : has_only(data, {"clicks", "items", "settings", "snapshots"})))
        return support::failure("data bundle has unexpected data sections");
    DataBundle bundle;
    if (auto failed = read_trend_rows(data, bundle)) return *std::move(failed);
    if (has_users) {
        if (auto failed = read_user_rows(data, bundle)) return *std::move(failed);
    }
    return bundle;
}

support::Expected<BundleText> write_bundle(Database* database, support::UtcTime exported_at) {
    std::optional<Transaction> reading; // 全部の表を、同じ時点で読む
    if (database != nullptr) reading.emplace(*database, lapilli::sqlite::TransactionMode::deferred);
    BundleWriter writer(database, exported_at);
    BundleText written;
    written.counts.settings = writer.write(kSettings);
    written.counts.snapshots = writer.write(kSnapshots);
    written.counts.items = writer.write(kItems);
    written.counts.clicks = writer.write(kClicks);
    (void)writer.write(kUserInterests);
    written.counts.user_clicks = writer.write(kUserClicks);
    if (writer.is_too_large())
        return support::failure("data bundle is larger than the format allows");
    written.text = std::move(writer).finish();
    return written;
}

support::Expected<BundleCounts> import_bundle(Database& database, const DataBundle& bundle) {
    Transaction writing(database); // 調べてから書くまでの間に、ほかから書かせない
    if (has_existing_data(database))
        return support::failure("Tendentia already has trend data; import refuses to overwrite it");
    insert_rows(database, bundle);
    writing.commit();
    return BundleCounts{.settings = bundle.settings.size(),
                        .snapshots = bundle.snapshots.size(),
                        .items = bundle.items.size(),
                        .clicks = bundle.clicks.size(),
                        .user_clicks = bundle.user_clicks.size()};
}

} // namespace tendentia::transfer
