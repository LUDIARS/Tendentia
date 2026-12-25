// Domain: trend-analysis
#include "research/research_store.h"

#include "analysis/analysis_store.h"
#include "x_sample/x_store.h"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>

namespace tendentia::research {
namespace {

using analysis::day_text;
using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;

constexpr std::string_view kSettingsKey = "research";

constexpr const char* kTables = R"sql(
CREATE TABLE IF NOT EXISTS analysis_settings (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS research_runs (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  job         TEXT NOT NULL,
  subject     TEXT NOT NULL,
  finished_on TEXT NOT NULL,
  is_ok       INTEGER NOT NULL,
  reason      TEXT NOT NULL,
  kept        INTEGER NOT NULL,
  dropped     INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_research_runs_day ON research_runs(finished_on);
CREATE TABLE IF NOT EXISTS research_rows (
  run_id INTEGER NOT NULL REFERENCES research_runs(id) ON DELETE CASCADE,
  number INTEGER NOT NULL,
  row    TEXT NOT NULL,
  PRIMARY KEY (run_id, number)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_notes (
  day       TEXT NOT NULL,
  topic_key TEXT NOT NULL,
  number    INTEGER NOT NULL,
  text      TEXT NOT NULL,
  evidence  TEXT NOT NULL,
  PRIMARY KEY (day, topic_key, number)
) WITHOUT ROWID;
)sql";

} // namespace

void ensure_research_tables(Database& analysis) {
    analysis.exec(kTables);
    x_sample::ensure_x_tables(analysis); // T-7 は、標本を取った話題だけに頼む
}

ResearchSettings load_settings(Database& analysis) {
    std::optional<std::string> text;
    analysis.prepare("SELECT value FROM analysis_settings WHERE key = ?")
        .bind_all(kSettingsKey)
        .for_each([&](const Statement& row) { text = row.column_text(0); });
    if (!text) return default_settings();
    try {
        const auto settings = read_settings(Json::parse(*text));
        return settings ? *settings : default_settings(); // 読めなければ「切」に戻す
    } catch (const portus::JsonError&) {
        return default_settings();
    }
}

void save_settings(Database& analysis, const ResearchSettings& settings) {
    analysis
        .prepare(
            "INSERT INTO analysis_settings (key, value) VALUES (?, ?) "
            "ON CONFLICT(key) DO UPDATE SET value = excluded.value")
        .bind_all(kSettingsKey, to_json(settings).dump())
        .run();
}

void record_run(Database& analysis, const RunRecord& run, std::span<const Json> rows) {
    const std::int64_t id =
        analysis
            .prepare(
                "INSERT INTO research_runs (job, subject, finished_on, is_ok, reason, kept, "
                "dropped) VALUES (?, ?, ?, ?, ?, ?, ?)")
            .bind_all(run.job, run.subject, day_text(run.finished_on), run.is_ok ? 1 : 0,
                      run.reason, run.kept, run.dropped)
            .run()
            .last_insert_rowid;
    Statement insert =
        analysis.prepare("INSERT INTO research_rows (run_id, number, row) VALUES (?, ?, ?)");
    int number = 0;
    for (const Json& row : rows) insert.bind_all(id, ++number, row.dump()).run();
}

std::vector<RunRecord> runs_since(Database& analysis, analysis::TrendDay day) {
    std::vector<RunRecord> runs;
    analysis
        .prepare(
            "SELECT job, subject, finished_on, is_ok, reason, kept, dropped FROM research_runs "
            "WHERE finished_on >= ? ORDER BY id")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            runs.push_back(
                {.job = row.column_text(0),
                 .subject = row.column_text(1),
                 .finished_on =
                     analysis::day_from_text(row.column_text(2)).value_or(analysis::TrendDay{}),
                 .is_ok = row.column_int64(3) != 0,
                 .reason = row.column_text(4),
                 .kept = row.column_int64(5),
                 .dropped = row.column_int64(6)});
        });
    return runs;
}

void add_grok_evidence(Database& analysis, analysis::TrendDay day, std::string_view topic_key,
                       std::span<const Json> rows) {
    std::int64_t number = 0;
    analysis
        .prepare(
            "SELECT COALESCE(MAX(number), 0) FROM analysis_evidence WHERE day = ? AND "
            "topic_key = ?")
        .bind_all(day_text(day), topic_key)
        .for_each([&](const Statement& row) { number = row.column_int64(0); });
    Statement insert = analysis.prepare(
        "INSERT INTO analysis_evidence (day, topic_key, number, origin, site_name, at, text) "
        "VALUES (?, ?, ?, 'grok', ?, ?, ?)");
    for (const Json& row : rows) {
        insert
            .bind_all(day_text(day), topic_key, ++number, row.at("site").as_string(),
                      row.at("at").as_string(), row.at("claim").as_string())
            .run();
    }
}

std::vector<NumberedEvidence> evidence_for(Database& analysis, analysis::TrendDay day,
                                           std::string_view topic_key) {
    std::vector<NumberedEvidence> evidence;
    analysis
        .prepare(
            "SELECT number, text, site_name, at FROM analysis_evidence WHERE day = ? AND "
            "topic_key = ? ORDER BY number")
        .bind_all(day_text(day), topic_key)
        .for_each([&](const Statement& row) {
            const auto time = support::time_from_iso(row.column_text(3));
            evidence.push_back(
                {.number = static_cast<int>(row.column_int64(0)),
                 .text = row.column_text(1),
                 .site_name = row.column_text(2),
                 .time_text = time ? support::japan_time_text(*time) : std::string()});
        });
    return evidence;
}

void record_notes(Database& analysis, analysis::TrendDay day, std::string_view topic_key,
                  std::span<const ContextNote> notes) {
    Statement insert = analysis.prepare(
        "INSERT INTO analysis_notes (day, topic_key, number, text, evidence) "
        "VALUES (?, ?, ?, ?, ?)");
    int number = 0;
    for (const ContextNote& note : notes) {
        Json evidence = Json::array();
        for (const int cited : note.evidence) evidence.push_back(cited);
        insert.bind_all(day_text(day), topic_key, ++number, note.text, evidence.dump()).run();
    }
}

std::map<std::string, std::vector<ContextNote>> notes_on(Database& analysis,
                                                         analysis::TrendDay day) {
    std::map<std::string, std::vector<ContextNote>> notes;
    analysis
        .prepare(
            "SELECT topic_key, text, evidence FROM analysis_notes WHERE day = ? "
            "ORDER BY topic_key, number")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            ContextNote& note = notes[row.column_text(0)].emplace_back(
                ContextNote{.text = row.column_text(1), .evidence = {}});
            const Json evidence = Json::parse(row.column_text(2));
            for (const Json& cited : evidence.items())
                note.evidence.push_back(static_cast<int>(cited.as_number()));
        });
    return notes;
}

std::vector<Miss> misses_on(Database& analysis, analysis::TrendDay day) {
    constexpr double kSure = 0.8;
    std::vector<Miss> misses;
    analysis
        .prepare(
            "SELECT p.topic_key, t.title, p.horizon_days, p.value, f.is_listed "
            "FROM analysis_forecasts p JOIN analysis_followups f ON f.day = p.day "
            "AND f.topic_key = p.topic_key AND f.horizon_days = p.horizon_days "
            "JOIN analysis_topics t ON t.day = p.day AND t.topic_key = p.topic_key "
            "WHERE p.method = ? AND p.is_replay = 0 "
            "AND p.day = date(?, '-' || p.horizon_days || ' days') "
            "AND ((p.value >= ? AND f.is_listed = 0) OR (p.value <= ? AND f.is_listed = 1)) "
            "ORDER BY ABS(p.value - f.is_listed) DESC, p.topic_key")
        .bind_all(analysis::kStayMethod, day_text(day), kSure, 1 - kSure)
        .for_each([&](const Statement& row) {
            misses.push_back({.topic_key = row.column_text(0),
                              .title = row.column_text(1),
                              .horizon_days = static_cast<int>(row.column_int64(2)),
                              .probability = row.column_double(3),
                              .is_listed = row.column_int64(4) != 0});
        });
    return misses;
}

std::map<std::string, std::vector<std::string>> population_sources(Database& analysis,
                                                                   analysis::TrendDay from) {
    std::map<std::string, std::vector<std::string>> sources;
    analysis
        .prepare(
            "SELECT r.subject, w.row FROM research_rows w JOIN research_runs r ON r.id = w.run_id "
            "WHERE r.job = ? AND r.finished_on >= ? ORDER BY w.run_id, w.number")
        .bind_all(grok::job_id(grok::Job::Population), day_text(from))
        .for_each([&](const Statement& row) {
            const Json source = Json::parse(row.column_text(1));
            const auto part = [&](const char* name) { return source.at(name).as_string(); };
            std::string text = std::format("{}: {}{} ({}、{}", part("scope"), part("value"),
                                           part("unit"), part("group"), part("region"));
            for (const char* name : {"period", "publisher"})
                if (!part(name).empty()) text += "、" + part(name);
            sources[row.column_text(0)].push_back(text + ")");
        });
    return sources;
}

void prune_research_before(Database& analysis, analysis::TrendDay day) {
    analysis.prepare("DELETE FROM research_runs WHERE finished_on < ?")
        .bind_all(day_text(day))
        .run();
    analysis.prepare("DELETE FROM analysis_notes WHERE day < ?").bind_all(day_text(day)).run();
}

} // namespace tendentia::research
