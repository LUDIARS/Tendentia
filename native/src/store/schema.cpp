// Domain: service-runtime
#include "store/schema.h"

namespace tendentia::store {
namespace {

// clang-format off
constexpr const char* kSettings = R"sql(
    CREATE TABLE IF NOT EXISTS app_settings (
      key   TEXT PRIMARY KEY,
      value TEXT
    );
  )sql";

constexpr const char* kTrend = R"sql(
    CREATE TABLE IF NOT EXISTS trend_snapshots (
      id         INTEGER PRIMARY KEY AUTOINCREMENT,
      source_id  TEXT NOT NULL,
      genre      TEXT NOT NULL,
      fetched_at TEXT NOT NULL,
      ok         INTEGER NOT NULL,
      error      TEXT
    );

    CREATE TABLE IF NOT EXISTS trend_items (
      id          INTEGER PRIMARY KEY AUTOINCREMENT,
      snapshot_id INTEGER NOT NULL REFERENCES trend_snapshots(id) ON DELETE CASCADE,
      rank        INTEGER NOT NULL,
      title       TEXT NOT NULL,
      subtitle    TEXT,
      url         TEXT,
      metric      TEXT,
      item_key    TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS trend_clicks (
      id         INTEGER PRIMARY KEY AUTOINCREMENT,
      item_key   TEXT NOT NULL,
      genre      TEXT NOT NULL,
      source_id  TEXT NOT NULL,
      clicked_at TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS user_interest (
      user_id    TEXT PRIMARY KEY,
      value      TEXT NOT NULL,
      updated_at TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS user_clicks (
      id         INTEGER PRIMARY KEY AUTOINCREMENT,
      user_id    TEXT NOT NULL,
      item_key   TEXT NOT NULL,
      title      TEXT,
      genre      TEXT NOT NULL,
      source_id  TEXT NOT NULL,
      clicked_at TEXT NOT NULL
    );

    CREATE INDEX IF NOT EXISTS idx_trend_clicks_at ON trend_clicks(clicked_at);
    CREATE INDEX IF NOT EXISTS idx_user_clicks_user ON user_clicks(user_id, clicked_at);
    CREATE INDEX IF NOT EXISTS idx_user_clicks_at ON user_clicks(clicked_at);
    CREATE INDEX IF NOT EXISTS idx_trend_snapshots_source ON trend_snapshots(source_id, fetched_at);
    CREATE INDEX IF NOT EXISTS idx_trend_items_snapshot ON trend_items(snapshot_id);
    CREATE INDEX IF NOT EXISTS idx_trend_items_key ON trend_items(item_key);
  )sql";
// clang-format on

} // namespace

void ensure_schema(lapilli::sqlite::Database& database) {
    database.exec(kSettings);
    database.exec(kTrend);
}

} // namespace tendentia::store
