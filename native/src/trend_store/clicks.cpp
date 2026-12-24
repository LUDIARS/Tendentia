// Domain: trend-crawler
#include "trend_store/clicks.h"

#include <portus/web/text/text.hpp>

#include <optional>
#include <string>

namespace tendentia::trend_store {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;

using Counts = std::map<std::string, std::int64_t, std::less<>>;

Counts read_counts(Statement& statement) {
    Counts counts;
    statement.for_each(
        [&](const Statement& row) { counts.emplace(row.column_text(0), row.column_int64(1)); });
    return counts;
}

trend::ClickStats make_stats(Counts by_genre, Counts by_key) {
    trend::ClickStats stats{
        .total = 0, .by_genre = std::move(by_genre), .by_key = std::move(by_key)};
    for (const auto& [genre, count] : stats.by_genre) stats.total += count;
    return stats;
}

} // namespace

void record_click(Database& database, const trend::ClickInput& click, support::UtcTime at) {
    database
        .prepare(
            "INSERT INTO trend_clicks (item_key, genre, source_id, clicked_at) "
            "VALUES (?, ?, ?, ?)")
        .bind_all(click.key, trend::genre_id(click.genre), click.source_id, support::iso_text(at))
        .run();
}

trend::ClickStats click_stats(Database& database, support::UtcTime now) {
    const std::string since = support::iso_text(now - kClickWindow);
    return make_stats(read_counts(database
                                      .prepare("SELECT genre, COUNT(*) FROM trend_clicks "
                                               "WHERE clicked_at >= ? GROUP BY genre")
                                      .bind_all(since)),
                      read_counts(database
                                      .prepare("SELECT item_key, COUNT(*) FROM trend_clicks "
                                               "WHERE clicked_at >= ? GROUP BY item_key")
                                      .bind_all(since)));
}

std::int64_t prune_clicks_before(Database& database, std::string_view cutoff) {
    return database.prepare("DELETE FROM trend_clicks WHERE clicked_at < ?")
        .bind_all(cutoff)
        .run()
        .changes;
}

void record_user_click(Database& database, std::string_view user_id, const trend::ClickInput& click,
                       support::UtcTime at) {
    constexpr std::size_t kMaxTitleUnits = 1'000;
    std::optional<std::string> title;
    if (click.title) title = portus::web::js::slice_units(*click.title, kMaxTitleUnits);
    database
        .prepare(
            "INSERT INTO user_clicks (user_id, item_key, title, genre, source_id, clicked_at) "
            "VALUES (?, ?, ?, ?, ?, ?)")
        .bind_all(user_id, click.key, title, trend::genre_id(click.genre), click.source_id,
                  support::iso_text(at))
        .run();
}

trend::ClickStats user_click_stats(Database& database, std::string_view user_id,
                                   support::UtcTime now) {
    const std::string since = support::iso_text(now - kClickWindow);
    return make_stats(
        read_counts(database
                        .prepare("SELECT genre, COUNT(*) FROM user_clicks "
                                 "WHERE user_id = ? AND clicked_at >= ? GROUP BY genre")
                        .bind_all(user_id, since)),
        read_counts(database
                        .prepare("SELECT item_key, COUNT(*) FROM user_clicks "
                                 "WHERE user_id = ? AND clicked_at >= ? GROUP BY item_key")
                        .bind_all(user_id, since)));
}

std::int64_t prune_user_clicks_before(Database& database, std::string_view cutoff) {
    return database.prepare("DELETE FROM user_clicks WHERE clicked_at < ?")
        .bind_all(cutoff)
        .run()
        .changes;
}

} // namespace tendentia::trend_store
