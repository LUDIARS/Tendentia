// Domain: trend-analysis
#include "x_sample/x_store.h"

#include <array>

namespace tendentia::x_sample {
namespace {

using analysis::day_text;
using analysis::TrendDay;
using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;

constexpr std::string_view kSettingsKey = "x";

constexpr const char* kTables = R"sql(
CREATE TABLE IF NOT EXISTS analysis_settings (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS x_requests (
  id       INTEGER PRIMARY KEY AUTOINCREMENT,
  kind     TEXT NOT NULL,
  subject  TEXT NOT NULL,
  day      TEXT NOT NULL,
  asked_at TEXT NOT NULL,
  cost     INTEGER NOT NULL,
  is_ok    INTEGER,
  reason   TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS idx_x_requests_day ON x_requests(day);
CREATE INDEX IF NOT EXISTS idx_x_requests_asked ON x_requests(asked_at);
CREATE TABLE IF NOT EXISTS x_counts (
  day        TEXT NOT NULL,
  topic_key  TEXT NOT NULL,
  last_day   INTEGER NOT NULL,
  day_before INTEGER NOT NULL,
  PRIMARY KEY (day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS x_tallies (
  id        INTEGER PRIMARY KEY AUTOINCREMENT,
  day       TEXT NOT NULL,
  topic_key TEXT NOT NULL,
  tally     TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_x_tallies_day ON x_tallies(day);
)sql";

constexpr std::array<std::string_view, 3> kKinds{"count", "topic", "usual"};

RequestKind kind_from(std::string_view id) {
    for (std::size_t i = 0; i < kKinds.size(); ++i)
        if (kKinds.at(i) == id) return static_cast<RequestKind>(i);
    return RequestKind::Count;
}

} // namespace

void ensure_x_tables(Database& analysis) { analysis.exec(kTables); }

XSettings load_x_settings(Database& analysis) {
    const std::optional<std::string> text =
        analysis.prepare("SELECT value FROM analysis_settings WHERE key = ?")
            .bind_all(kSettingsKey)
            .first([](const Statement& row) { return row.column_text(0); });
    if (!text) return {};
    try {
        const auto settings = read_x_settings(Json::parse(*text));
        return settings ? *settings : XSettings(); // 読めなければ「切」に戻す
    } catch (const portus::JsonError&) {
        return {};
    }
}

void save_x_settings(Database& analysis, const XSettings& settings) {
    analysis
        .prepare(
            "INSERT INTO analysis_settings (key, value) VALUES (?, ?) "
            "ON CONFLICT(key) DO UPDATE SET value = excluded.value")
        .bind_all(kSettingsKey, to_json(settings).dump())
        .run();
}

std::int64_t record_request(Database& analysis, const RequestRecord& request, support::UtcTime now,
                            MicroDollars highest_cost) {
    return analysis
        .prepare(
            "INSERT INTO x_requests (kind, subject, day, asked_at, cost) VALUES (?, ?, ?, ?, ?)")
        .bind_all(kKinds.at(static_cast<std::size_t>(request.kind)), request.subject,
                  day_text(request.day), support::iso_text(now), highest_cost)
        .run()
        .last_insert_rowid;
}

void settle_request(Database& analysis, std::int64_t id, MicroDollars cost) {
    analysis.prepare("UPDATE x_requests SET is_ok = 1, cost = ? WHERE id = ?")
        .bind_all(cost, id)
        .run();
}

void fail_request(Database& analysis, std::int64_t id, std::string_view reason) {
    analysis.prepare("UPDATE x_requests SET is_ok = 0, reason = ? WHERE id = ?")
        .bind_all(reason, id)
        .run();
}

std::vector<RequestRecord> requests_since(Database& analysis, TrendDay day) {
    std::vector<RequestRecord> requests;
    analysis
        .prepare(
            "SELECT kind, subject, day, is_ok, reason FROM x_requests WHERE day >= ? ORDER BY id")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            const auto is_ok = row.column_optional<std::int64_t>(3);
            requests.push_back({.kind = kind_from(row.column_text(0)),
                                .subject = row.column_text(1),
                                .day = analysis::day_from_text(row.column_text(2)).value_or(day),
                                .is_ok = is_ok ? std::optional(*is_ok != 0) : std::nullopt,
                                .reason = row.column_text(4)});
        });
    return requests;
}

MicroDollars spent_in_month(Database& analysis, support::UtcTime now) {
    constexpr std::size_t kMonthLength = 7; // "2026-12"
    const std::string month = support::iso_text(now).substr(0, kMonthLength);
    return analysis
        .prepare(
            "SELECT COALESCE(SUM(cost), 0) FROM x_requests WHERE asked_at >= ? AND asked_at < ?")
        .bind_all(month, month + "~") // "~" は、数字や "-" より後に並ぶ
        .first([](const Statement& row) { return row.column_int64(0); })
        .value_or(0);
}

void record_counts(Database& analysis, TrendDay day, std::string_view topic_key,
                   const PostCounts& counts) {
    analysis
        .prepare(
            "INSERT INTO x_counts (day, topic_key, last_day, day_before) VALUES (?, ?, ?, ?) "
            "ON CONFLICT(day, topic_key) DO UPDATE SET last_day = excluded.last_day, "
            "day_before = excluded.day_before")
        .bind_all(day_text(day), topic_key, counts.last_day, counts.day_before)
        .run();
}

std::map<std::string, PostCounts> counts_on(Database& analysis, TrendDay day) {
    std::map<std::string, PostCounts> counts;
    analysis.prepare("SELECT topic_key, last_day, day_before FROM x_counts WHERE day = ?")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            counts[row.column_text(0)] = {.last_day = row.column_int64(1),
                                          .day_before = row.column_int64(2)};
        });
    return counts;
}

void add_tally(Database& analysis, TrendDay day, std::string_view topic_key, const Tally& tally) {
    analysis.prepare("INSERT INTO x_tallies (day, topic_key, tally) VALUES (?, ?, ?)")
        .bind_all(day_text(day), topic_key, to_json(tally).dump())
        .run();
}

std::map<std::string, Tally> tallies_between(Database& analysis, TrendDay from, TrendDay until) {
    std::map<std::string, Tally> tallies;
    analysis.prepare("SELECT topic_key, tally FROM x_tallies WHERE day >= ? AND day <= ?")
        .bind_all(day_text(from), day_text(until))
        .for_each([&](const Statement& row) {
            tallies[row.column_text(0)].add(tally_from_json(Json::parse(row.column_text(1))));
        });
    return tallies;
}

std::vector<std::string> sampled_topics(Database& analysis, TrendDay day) {
    std::vector<std::string> keys;
    analysis.prepare("SELECT DISTINCT topic_key FROM x_tallies WHERE day = ? AND topic_key <> ''")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) { keys.push_back(row.column_text(0)); });
    return keys;
}

void prune_x_before(Database& analysis, TrendDay day) {
    for (const char* sql :
         {"DELETE FROM x_requests WHERE day < ?", "DELETE FROM x_counts WHERE day < ?",
          "DELETE FROM x_tallies WHERE day < ?"})
        analysis.prepare(sql).bind_all(day_text(day)).run();
}

} // namespace tendentia::x_sample
