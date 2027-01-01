// Domain: service-runtime
#include "store/database.h"
#include "support/file_text.h"
#include "support/path_text.h"
#include "testing.h"
#include "transfer/bundle_file.h"
#include "transfer/commands.h"
#include "transfer/data_bundle.h"
#include "trend_store/settings.h"

#include <portus/crypto.hpp>
#include <portus/json.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::transfer;
using portus::Json;

constexpr support::UtcTime kNow =
    std::chrono::sys_days{std::chrono::year{2026} / 10 / 14} + std::chrono::hours(9);

void seed(lapilli::sqlite::Database& database) {
    trend_store::write_setting(database, "trend_crawler.interest", R"({"keywords":["AI"]})");
    trend_store::write_setting(database, "other.setting", "x");
    database.exec(R"sql(
        INSERT INTO trend_snapshots VALUES
          (7, 'hn', 'tech', '2026-10-14T00:00:00.000Z', 1, NULL),
          (8, 'gn', 'youth', '2026-10-14T00:00:00.000Z', 0, 'HTTP 429');
        INSERT INTO trend_items (snapshot_id, rank, title, subtitle, url, metric, item_key) VALUES
          (7, 1, '題名 "引用" と改行' || char(10), NULL, 'https://example.com', '10 points', 'k');
        INSERT INTO trend_clicks (item_key, genre, source_id, clicked_at) VALUES
          ('k', 'tech', 'hn', '2026-10-14T01:00:00.000Z');
        INSERT INTO user_interest VALUES ('u1', '{}', '2026-10-14T02:00:00.000Z');
        INSERT INTO user_clicks (user_id, item_key, title, genre, source_id, clicked_at) VALUES
          ('u1', 'k', NULL, 'tech', 'hn', '2026-10-14T03:00:00.000Z');
    )sql");
}

std::string bundle_text(lapilli::sqlite::Database* database) {
    const auto written = write_bundle(database, kNow);
    TENDENTIA_CHECK(written.has_value());
    return written ? written->text : std::string();
}

std::string failure_of(const Json& written) {
    const auto bundle = read_bundle(written);
    return bundle ? std::string() : bundle.error().message;
}

Json with(Json object, const char* name, Json value) {
    object.set(name, std::move(value));
    return object;
}

std::string text_of(const std::filesystem::path& path) { return support::utf8_from_path(path); }

support::Expected<std::string> run(std::string_view command,
                                   std::initializer_list<std::string> arguments,
                                   const std::filesystem::path& data_dir) {
    const std::vector<std::string_view> views(arguments.begin(), arguments.end());
    return run_transfer_command(command, views, data_dir);
}

std::string file_hash(const std::filesystem::path& path) {
    return portus::hex(portus::sha256(support::read_file(path).value()));
}

} // namespace

TENDENTIA_TEST("移行ファイル: 書き出して読み込むと同じデータになり、ほかの設定は運ばない") {
    testing::TempFolder folder;
    auto source = store::open_database(folder.path() / "source");
    seed(source);
    const std::string text = bundle_text(&source);
    TENDENTIA_CHECK(text.starts_with(
        R"({"service":"tendentia","format":"tendentia-data","version":2,"persistentData":true,)"
        R"("exportedAt":"2026-10-14T09:00:00.000Z","data":{"settings":[{"key":)"));
    TENDENTIA_CHECK(text.ends_with("}}\n"));
    TENDENTIA_CHECK(!text.contains("other.setting"));

    const auto bundle = read_bundle(Json::parse(text));
    TENDENTIA_CHECK(bundle.has_value());
    if (!bundle) return;
    auto target = store::open_database(folder.path() / "target");
    const auto counts = import_bundle(target, *bundle);
    TENDENTIA_CHECK(counts && counts->snapshots == 2 && counts->user_clicks == 1);
    TENDENTIA_CHECK_TEXT(bundle_text(&target), text);
    TENDENTIA_CHECK(!import_bundle(target, *bundle)); // もうデータがある
    TENDENTIA_CHECK_TEXT(bundle_text(&target), text);
}

TENDENTIA_TEST(
    "移行ファイル: DB も表も無ければ、どの表も空で書く。Memoria の DB には人ごとの表が無い") {
    const std::string empty = bundle_text(nullptr);
    TENDENTIA_CHECK(read_bundle(Json::parse(empty)).has_value());
    testing::TempFolder folder;
    lapilli::sqlite::OpenOptions options;
    options.create = true;
    auto bare = lapilli::sqlite::Database::open(text_of(folder.path() / "memoria.db"), options);
    TENDENTIA_CHECK_TEXT(bundle_text(&bare), empty);
}

TENDENTIA_TEST("移行ファイル: ほかのサービス、知らない項目、形の違う行は受け付けない") {
    const Json ok = Json::parse(bundle_text(nullptr));
    TENDENTIA_CHECK_TEXT(failure_of(with(ok, "service", "memoria")),
                         "data bundle belongs to 'memoria', not tendentia");
    TENDENTIA_CHECK_TEXT(failure_of(with(ok, "extra", 1)), "data bundle has unexpected fields");
    TENDENTIA_CHECK_TEXT(failure_of(with(ok, "version", 3)),
                         "unsupported data bundle format or version");
    TENDENTIA_CHECK_TEXT(failure_of(with(ok, "persistentData", false)),
                         "data bundle header is invalid");
    TENDENTIA_CHECK_TEXT(failure_of(Json(1)), "data bundle is not a JSON object");

    const auto with_rows = [&](const char* section, std::string_view rows) {
        return failure_of(with(ok, "data", with(ok.at("data"), section, Json::parse(rows))));
    };
    TENDENTIA_CHECK_TEXT(
        with_rows("items", R"([{"snapshot_id":99,"rank":1,"title":"x","subtitle":null,)"
                           R"("url":null,"metric":null,"item_key":"x"}])"),
        "items[0] の形が不正です");
    TENDENTIA_CHECK_TEXT(with_rows("settings", R"([{"key":"secret.token","value":"x"}])"),
                         "settings[0] の形が不正です");
    const std::string interest = R"({"user_id":"u","value":"{}","updated_at":"t"})";
    TENDENTIA_CHECK_TEXT(with_rows("userInterests", "[" + interest + "," + interest + "]"),
                         "data.userInterests has duplicate users");
    const std::string snapshot =
        R"({"id":1,"source_id":"s","genre":"g","fetched_at":"t","ok":1,"error":null})";
    TENDENTIA_CHECK_TEXT(with_rows("snapshots", "[" + snapshot + "," + snapshot + "]"),
                         "data.snapshots has duplicate ids");
}

TENDENTIA_TEST("移行ファイル: 人ごとの記録が無い版 1 も読む") {
    const Json newer = Json::parse(bundle_text(nullptr));
    TENDENTIA_CHECK_TEXT(failure_of(with(newer, "version", 1)),
                         "data bundle has unexpected data sections");
    const Json older_data = Json::parse(R"({"settings":[],"snapshots":[],"items":[],"clicks":[]})");
    TENDENTIA_CHECK_TEXT(failure_of(with(with(newer, "version", 1), "data", older_data)), "");
    TENDENTIA_CHECK_TEXT(failure_of(with(newer, "data", older_data)),
                         "data bundle has unexpected data sections");
}

TENDENTIA_TEST("移行ファイル: 上書きせず、持ち主だけが読める。SHA-256 が違えば読まない") {
    testing::TempFolder folder;
    const std::filesystem::path path = folder.path() / support::path_from_utf8("書き出し.bundle");
    const std::string text = bundle_text(nullptr);
    const auto hash = create_bundle_file(path, text);
    TENDENTIA_CHECK(hash && *hash == file_hash(path));
    TENDENTIA_CHECK(!create_bundle_file(path, text));
#if !defined(_WIN32)
    TENDENTIA_CHECK((std::filesystem::status(path).permissions() & std::filesystem::perms::all) ==
                    std::filesystem::perms(0600));
#endif
    if (!hash) return;
    TENDENTIA_CHECK(read_verified_bundle(path, *hash).has_value());
    const auto mismatch = read_verified_bundle(path, std::string(64, '0'));
    TENDENTIA_CHECK(!mismatch && mismatch.error().message == "sha256 mismatch");
    const auto malformed = read_verified_bundle(path, "xyz");
    TENDENTIA_CHECK(!malformed && malformed.error().message == "--sha256 must be 64 hex digits");
    TENDENTIA_CHECK(!read_verified_bundle(folder.path(), *hash)); // フォルダ
    TENDENTIA_CHECK(!read_verified_bundle(folder.path() / "none", *hash));

    const auto refused = [&](const char* name, std::string_view bytes) {
        const std::filesystem::path file = folder.path() / name;
        const auto written = create_bundle_file(file, bytes);
        return written && !read_verified_bundle(file, *written);
    };
    TENDENTIA_CHECK(refused("not-utf8.bundle", "{\"service\":\"\xFF\"}"));
    TENDENTIA_CHECK(refused("not-json.bundle", "{"));
}

TENDENTIA_TEST("移行ファイル: 日本語と絵文字の名前で作成して読み直せる") {
    testing::TempFolder folder;
    constexpr char name[] = "書き出し 🐈.bundle";
    const std::filesystem::path path = folder.path() / support::path_from_utf8(name);
    TENDENTIA_CHECK_TEXT(text_of(path.filename()), name);
    const std::string text = bundle_text(nullptr);
    const auto hash = create_bundle_file(path, text);
    TENDENTIA_CHECK(hash.has_value());
    if (!hash) return;
    TENDENTIA_CHECK(!create_bundle_file(path, "replacement"));
    TENDENTIA_CHECK(read_verified_bundle(path, *hash).has_value());
}

TENDENTIA_TEST("移行のコマンド: 書き出しと取り込みができ、失敗した取り込みは新しい DB を残さない") {
    testing::TempFolder folder;
    const std::filesystem::path source = folder.path() / "source";
    {
        auto database = store::open_database(source);
        seed(database);
    }
    const std::filesystem::path output = folder.path() / "out.bundle";
    const auto exported = run("data-export", {"--output", text_of(output)}, source);
    TENDENTIA_CHECK(exported &&
                    exported->starts_with("tendentia data export: 2 snapshots, 1 items,"));
    TENDENTIA_CHECK(!run("data-export", {"--output", text_of(output)}, source));

    const std::string hash = file_hash(output);
    const std::filesystem::path target = folder.path() / "target";
    const auto import = [&](const std::filesystem::path& data_dir, const std::string& sha256) {
        return run("data-import", {"--sha256", sha256, "--input", text_of(output)}, data_dir);
    };
    TENDENTIA_CHECK(import(target, hash).has_value());
    const auto again = import(target, hash);
    TENDENTIA_CHECK(!again && again.error().message.contains("already has trend data"));
    TENDENTIA_CHECK(std::filesystem::exists(target / store::kDatabaseFile)); // 元からの DB は残す

    const std::filesystem::path untouched = folder.path() / "untouched";
    TENDENTIA_CHECK(!import(untouched, std::string(64, '0')));
    TENDENTIA_CHECK(!std::filesystem::exists(untouched / store::kDatabaseFile));

    const std::filesystem::path migrated = folder.path() / "migrated.bundle";
    const auto from_memoria =
        run("memoria-export",
            {"--memoria-db", text_of(source / store::kDatabaseFile), "--output", text_of(migrated)},
            folder.path());
    TENDENTIA_CHECK(from_memoria && from_memoria->ends_with(file_hash(migrated) + "\n"));
}

TENDENTIA_TEST("移行のコマンド: 引数は決めた名前を 1 回ずつ、パスは絶対パスだけ") {
    testing::TempFolder folder;
    const std::string path = text_of(folder.path() / "a");
    const auto message = [&](std::initializer_list<std::string> arguments) {
        const auto done = run("data-import", arguments, folder.path());
        return done ? std::string() : done.error().message;
    };
    const std::string usage = "expected arguments: --input --sha256";
    TENDENTIA_CHECK_TEXT(message({}), usage);
    TENDENTIA_CHECK_TEXT(message({"--input", path, "--input", path}), usage);
    TENDENTIA_CHECK_TEXT(message({"--input", path, "--output", path}), usage);
    TENDENTIA_CHECK_TEXT(message({"--input", "relative", "--sha256", "x"}),
                         "--input must be an absolute path");
    TENDENTIA_CHECK(!run("unknown", {}, folder.path()));
}
