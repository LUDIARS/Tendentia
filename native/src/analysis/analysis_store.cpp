// Domain: trend-analysis
#include "analysis/analysis_store.h"

#include "support/path_text.h"

#include <chrono>
#include <cmath>
#include <tuple>
#include <utility>

namespace tendentia::analysis {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;

constexpr std::chrono::days kScoreWindow{90};

constexpr const char* kTables = R"sql(
CREATE TABLE IF NOT EXISTS analysis_days (
  day         TEXT PRIMARY KEY,
  observed_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS analysis_topics (
  day            TEXT NOT NULL REFERENCES analysis_days(day),
  topic_key      TEXT NOT NULL,
  title          TEXT NOT NULL,
  genre          TEXT NOT NULL,
  best_rank      INTEGER NOT NULL,
  site_count     INTEGER NOT NULL,
  first_day      TEXT NOT NULL,
  is_start_known INTEGER NOT NULL,
  momentum       TEXT NOT NULL,
  PRIMARY KEY (day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_signals (
  day       TEXT NOT NULL,
  topic_key TEXT NOT NULL,
  source_id TEXT NOT NULL,
  amount    REAL,
  PRIMARY KEY (day, topic_key, source_id),
  FOREIGN KEY (day, topic_key) REFERENCES analysis_topics(day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_followups (
  day          TEXT NOT NULL,
  topic_key    TEXT NOT NULL,
  horizon_days INTEGER NOT NULL,
  is_listed    INTEGER,
  PRIMARY KEY (day, topic_key, horizon_days),
  FOREIGN KEY (day, topic_key) REFERENCES analysis_topics(day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_forecasts (
  day          TEXT NOT NULL,
  topic_key    TEXT NOT NULL,
  subject      TEXT NOT NULL,
  horizon_days INTEGER NOT NULL,
  value        REAL NOT NULL,
  low          REAL NOT NULL,
  high         REAL NOT NULL,
  unchanged    REAL NOT NULL,
  overall      REAL,
  sample_count INTEGER NOT NULL,
  basis        TEXT NOT NULL,
  method       TEXT NOT NULL,
  is_replay    INTEGER NOT NULL,
  made_at      TEXT NOT NULL,
  PRIMARY KEY (day, topic_key, subject, horizon_days),
  FOREIGN KEY (day, topic_key) REFERENCES analysis_topics(day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_causes (
  day            TEXT NOT NULL,
  topic_key      TEXT NOT NULL,
  started_at     TEXT NOT NULL,
  is_start_known INTEGER NOT NULL,
  triggers       TEXT NOT NULL,
  genres         TEXT NOT NULL,
  related        TEXT NOT NULL,
  seen_before    TEXT,
  PRIMARY KEY (day, topic_key),
  FOREIGN KEY (day, topic_key) REFERENCES analysis_topics(day, topic_key)
) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS analysis_evidence (
  day       TEXT NOT NULL,
  topic_key TEXT NOT NULL,
  number    INTEGER NOT NULL,
  origin    TEXT NOT NULL,
  site_name TEXT NOT NULL,
  at        TEXT NOT NULL,
  text      TEXT NOT NULL,
  PRIMARY KEY (day, topic_key, number),
  FOREIGN KEY (day, topic_key) REFERENCES analysis_topics(day, topic_key)
) WITHOUT ROWID;
CREATE TRIGGER IF NOT EXISTS analysis_topics_are_final BEFORE UPDATE ON analysis_topics
  BEGIN SELECT RAISE(ABORT, 'topics are final'); END;
CREATE TRIGGER IF NOT EXISTS analysis_followups_are_final BEFORE UPDATE ON analysis_followups
  BEGIN SELECT RAISE(ABORT, 'followups are final'); END;
CREATE TRIGGER IF NOT EXISTS analysis_forecasts_are_final BEFORE UPDATE ON analysis_forecasts
  BEGIN SELECT RAISE(ABORT, 'forecasts are final'); END;
)sql";

std::optional<TrendDay> read_day(Statement& statement) {
    std::optional<std::string> text;
    statement.for_each([&](const Statement& row) { text = row.column_optional<std::string>(0); });
    return text ? day_from_text(*text) : std::nullopt;
}

TrendDay day_in(const Statement& row, int column) {
    return day_from_text(row.column_text(column)).value_or(TrendDay{});
}

int flag(bool is_set) { return is_set ? 1 : 0; }

int weight_of(Momentum momentum) {
    switch (momentum) {
        case Momentum::Up: return 3;
        case Momentum::New: return 2;
        case Momentum::Same: return 1;
        case Momentum::Down:
        case Momentum::Unknown: return 0;
    }
    return 0;
}

} // namespace

Database open_analysis_database(const std::filesystem::path& data_dir) {
    std::filesystem::create_directories(data_dir);
    lapilli::sqlite::OpenOptions options;
    options.create = true;
    options.wal = true;
    options.foreign_keys = true;
    Database database =
        Database::open(support::utf8_from_path(data_dir / std::string(kAnalysisFile)), options);
    database.exec(kTables);
    return database;
}

Segment RecordedTopic::segment_on(TrendDay day) const {
    return {.momentum = momentum,
            .group = group_of(topic.genre),
            .age = age_of((day - first_day).count(), is_start_known)};
}

bool is_wider(const RecordedTopic& a, const RecordedTopic& b) {
    const auto place = [](const RecordedTopic& recorded) {
        return std::tuple(-static_cast<std::int64_t>(recorded.topic.site_count),
                          -weight_of(recorded.momentum), recorded.topic.best_rank);
    };
    return place(a) < place(b);
}

std::optional<TrendDay> last_day(Database& analysis) {
    Statement statement = analysis.prepare("SELECT MAX(day) FROM analysis_days");
    return read_day(statement);
}

std::optional<TrendDay> day_before(Database& analysis, TrendDay day) {
    Statement statement = analysis.prepare("SELECT MAX(day) FROM analysis_days WHERE day < ?");
    statement.bind_all(day_text(day));
    return read_day(statement);
}

support::UtcTime observed_at(Database& analysis, TrendDay day) {
    std::optional<support::UtcTime> at;
    analysis.prepare("SELECT observed_at FROM analysis_days WHERE day = ?")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) { at = support::time_from_iso(row.column_text(0)); });
    return at.value_or(start_of(day));
}

void record_day(Database& analysis, TrendDay day, support::UtcTime observed_at,
                std::span<const RecordedTopic> topics) {
    const std::string text = day_text(day);
    analysis.prepare("INSERT INTO analysis_days (day, observed_at) VALUES (?, ?)")
        .bind_all(text, support::iso_text(observed_at))
        .run();
    Statement insert_topic = analysis.prepare(
        "INSERT INTO analysis_topics (day, topic_key, title, genre, best_rank, site_count, "
        "first_day, is_start_known, momentum) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
    Statement insert_signal = analysis.prepare(
        "INSERT INTO analysis_signals (day, topic_key, source_id, amount) VALUES (?, ?, ?, ?)");
    for (const RecordedTopic& recorded : topics) {
        const Topic& topic = recorded.topic;
        insert_topic
            .bind_all(text, topic.key, topic.title, trend::genre_id(topic.genre), topic.best_rank,
                      static_cast<std::int64_t>(topic.site_count), day_text(recorded.first_day),
                      flag(recorded.is_start_known), momentum_id(recorded.momentum))
            .run();
        for (const std::string& source_id : topic.source_ids) {
            const auto amount = topic.amounts.find(source_id);
            insert_signal
                .bind_all(
                    text, topic.key, source_id,
                    amount == topic.amounts.end() ? std::nullopt : std::optional(amount->second))
                .run();
        }
    }
}

std::vector<RecordedTopic> topics_on(Database& analysis, TrendDay day) {
    std::vector<RecordedTopic> topics;
    analysis
        .prepare(
            "SELECT topic_key, title, genre, best_rank, site_count, first_day, is_start_known, "
            "momentum FROM analysis_topics WHERE day = ? ORDER BY topic_key")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            topics.push_back({.topic = {.key = row.column_text(0),
                                        .title = row.column_text(1),
                                        .genre = trend::genre_from_id(row.column_text(2))
                                                     .value_or(trend::Genre::General),
                                        .best_rank = row.column_int64(3),
                                        .site_count = static_cast<std::size_t>(row.column_int64(4)),
                                        .source_ids = {},
                                        .amounts = {}},
                              .first_day = day_in(row, 5),
                              .is_start_known = row.column_int64(6) != 0,
                              .momentum = momentum_from_id(row.column_text(7))});
        });
    auto topic = topics.begin(); // どちらも話題のキーの順
    analysis
        .prepare(
            "SELECT topic_key, source_id, amount FROM analysis_signals WHERE day = ? "
            "ORDER BY topic_key")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            const std::string key = row.column_text(0);
            while (topic != topics.end() && topic->topic.key != key) ++topic;
            if (topic == topics.end()) return;
            const std::string source_id = row.column_text(1);
            topic->topic.source_ids.insert(source_id);
            if (const auto amount = row.column_optional<double>(2))
                topic->topic.amounts.emplace(source_id, *amount);
        });
    return topics;
}

void prune_days_before(Database& analysis, TrendDay day) {
    for (const char* sql :
         {"DELETE FROM analysis_evidence WHERE day < ?", // 親の行より先に消す
          "DELETE FROM analysis_causes WHERE day < ?",
          "DELETE FROM analysis_forecasts WHERE day < ?",
          "DELETE FROM analysis_followups WHERE day < ?",
          "DELETE FROM analysis_signals WHERE day < ?", "DELETE FROM analysis_topics WHERE day < ?",
          "DELETE FROM analysis_days WHERE day < ?"}) {
        analysis.prepare(sql).bind_all(day_text(day)).run();
    }
}

void record_followups(Database& analysis, TrendDay day, int horizon_days,
                      std::span<const Followup> followups) {
    Statement insert = analysis.prepare(
        "INSERT INTO analysis_followups (day, topic_key, horizon_days, is_listed) "
        "VALUES (?, ?, ?, ?)");
    for (const Followup& followup : followups) {
        insert
            .bind_all(day_text(day), followup.topic_key, horizon_days,
                      followup.is_listed ? std::optional(flag(*followup.is_listed)) : std::nullopt)
            .run();
    }
}

StayHistory stay_history(Database& analysis, TrendDay day) {
    StayHistory history;
    analysis
        .prepare(
            "SELECT f.horizon_days, t.momentum, t.genre, t.first_day, t.is_start_known, f.day, "
            "SUM(f.is_listed), COUNT(*) FROM analysis_followups f JOIN analysis_topics t "
            "ON t.day = f.day AND t.topic_key = f.topic_key WHERE f.is_listed IS NOT NULL "
            "AND date(f.day, '+' || f.horizon_days || ' days') <= ? "
            "GROUP BY f.horizon_days, t.momentum, t.genre, t.first_day, t.is_start_known, f.day")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            const auto genre =
                trend::genre_from_id(row.column_text(2)).value_or(trend::Genre::General);
            const std::int64_t days = (day_in(row, 5) - day_in(row, 3)).count();
            history.add({.momentum = momentum_from_id(row.column_text(1)),
                         .group = group_of(genre),
                         .age = age_of(days, row.column_int64(4) != 0)},
                        static_cast<int>(row.column_int64(0)),
                        {.stayed = row.column_int64(6), .total = row.column_int64(7)});
        });
    return history;
}

std::map<std::string, AmountSeries> amount_series(Database& analysis, TrendDay day) {
    std::map<std::string, AmountSeries> all;
    analysis
        .prepare(
            "SELECT source_id, topic_key, day, amount FROM analysis_signals "
            "WHERE amount > 0 AND day <= ? AND day > ? ORDER BY day")
        .bind_all(day_text(day), day_text(day - kScoreWindow))
        .for_each([&](const Statement& row) {
            all[row.column_text(0)][row.column_text(1)].push_back(
                {.day = day_in(row, 2).time_since_epoch().count(), .amount = row.column_double(3)});
        });
    return all;
}

void record_forecasts(Database& analysis, const ForecastBatch& batch) {
    Statement insert = analysis.prepare(
        "INSERT INTO analysis_forecasts (day, topic_key, subject, horizon_days, value, low, high, "
        "unchanged, overall, sample_count, basis, method, is_replay, made_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    for (const RecordedForecast& forecast : batch.forecasts) {
        insert
            .bind_all(day_text(batch.day), forecast.topic_key, forecast.subject,
                      forecast.horizon_days, forecast.value, forecast.low, forecast.high,
                      forecast.unchanged, forecast.overall, forecast.sample_count, forecast.basis,
                      forecast.method, flag(batch.is_replay), support::iso_text(batch.made_at))
            .run();
    }
}

std::vector<RecordedForecast> forecasts_on(Database& analysis, TrendDay day) {
    std::vector<RecordedForecast> forecasts;
    analysis
        .prepare(
            "SELECT topic_key, subject, horizon_days, value, low, high, unchanged, overall, "
            "sample_count, basis, method FROM analysis_forecasts WHERE day = ? "
            "ORDER BY topic_key, subject, horizon_days")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            forecasts.push_back({.topic_key = row.column_text(0),
                                 .subject = row.column_text(1),
                                 .horizon_days = static_cast<int>(row.column_int64(2)),
                                 .value = row.column_double(3),
                                 .low = row.column_double(4),
                                 .high = row.column_double(5),
                                 .unchanged = row.column_double(6),
                                 .overall = row.column_optional<double>(7),
                                 .sample_count = row.column_int64(8),
                                 .basis = row.column_text(9),
                                 .method = row.column_text(10)});
        });
    return forecasts;
}

Scores scores_on(Database& analysis, TrendDay day, bool is_replay) {
    Scores scores;
    analysis
        .prepare(
            "SELECT p.horizon_days, COUNT(*), "
            "AVG((p.value - f.is_listed) * (p.value - f.is_listed)), "
            "AVG((p.unchanged - f.is_listed) * (p.unchanged - f.is_listed)), "
            "AVG((p.overall - f.is_listed) * (p.overall - f.is_listed)) "
            "FROM analysis_forecasts p JOIN analysis_followups f ON f.day = p.day "
            "AND f.topic_key = p.topic_key AND f.horizon_days = p.horizon_days "
            "WHERE p.method = ? AND p.is_replay = ? AND p.day > ? AND f.is_listed IS NOT NULL "
            "GROUP BY p.horizon_days ORDER BY p.horizon_days")
        .bind_all(kStayMethod, flag(is_replay), day_text(day - kScoreWindow))
        .for_each([&](const Statement& row) {
            scores.stay.push_back({.horizon_days = static_cast<int>(row.column_int64(0)),
                                   .count = row.column_int64(1),
                                   .brier = row.column_double(2),
                                   .unchanged_brier = row.column_double(3),
                                   .overall_brier = row.column_double(4)});
        });
    std::map<int, AmountScore> by_horizon; // 途中は合計を入れておく
    analysis
        .prepare(
            "SELECT p.horizon_days, p.value, p.low, p.high, p.unchanged, s.amount "
            "FROM analysis_forecasts p JOIN analysis_signals s "
            "ON s.day = date(p.day, '+' || p.horizon_days || ' days') "
            "AND s.topic_key = p.topic_key AND s.source_id = p.subject "
            "WHERE p.method = ? AND p.is_replay = ? AND p.day > ? AND s.amount > 0")
        .bind_all(kAmountMethod, flag(is_replay), day_text(day - kScoreWindow))
        .for_each([&](const Statement& row) {
            const int horizon = static_cast<int>(row.column_int64(0));
            AmountScore& score =
                by_horizon.try_emplace(horizon, AmountScore{.horizon_days = horizon}).first->second;
            const double actual = row.column_double(5);
            const bool is_in_range =
                row.column_double(2) <= actual && actual <= row.column_double(3);
            ++score.count;
            score.in_range += is_in_range ? 1 : 0;
            score.error += std::abs(std::log(row.column_double(1) / actual));
            score.unchanged_error += std::abs(std::log(row.column_double(4) / actual));
        });
    for (auto& [horizon, score] : by_horizon) {
        const auto count = static_cast<double>(score.count);
        score.in_range /= count;
        score.error /= count;
        score.unchanged_error /= count;
        scores.amount.push_back(score);
    }
    return scores;
}

} // namespace tendentia::analysis
