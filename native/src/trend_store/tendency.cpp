// Domain: trend-crawler
#include "trend_store/tendency.h"

#include "trend/interest_shape.h"
#include "trend_store/clicks.h"
#include "trend_store/settings.h"

#include <algorithm>
#include <map>
#include <optional>

namespace tendentia::trend_store {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;

constexpr int kWeeks = 8;
constexpr std::size_t kWeeklyGenres = 5;
constexpr std::size_t kTopTopics = 10;

struct ClickRow {
    std::string key;
    std::optional<std::string> title;
    std::string genre;
    std::string clicked_at;
};

using GenreCounts = std::vector<std::pair<std::string, std::int64_t>>; // 見つけた順

void count_one(GenreCounts& counts, std::string_view genre) {
    const auto found = std::ranges::find(counts, genre, &GenreCounts::value_type::first);
    if (found == counts.end()) {
        counts.emplace_back(genre, 1);
    } else {
        ++found->second;
    }
}

std::vector<ClickRow> read_clicks(Database& database, std::string_view user_id,
                                  support::UtcTime now) {
    std::vector<ClickRow> rows;
    database
        .prepare(
            "SELECT item_key, title, genre, clicked_at FROM user_clicks "
            "WHERE user_id = ? AND clicked_at >= ? ORDER BY clicked_at")
        .bind_all(user_id, support::iso_text(now - kClickWindow))
        .for_each([&](const Statement& row) {
            rows.push_back({.key = row.column_text(0),
                            .title = row.column_optional<std::string>(1),
                            .genre = row.column_text(2),
                            .clicked_at = row.column_text(3)});
        });
    return rows;
}

std::vector<GenreShare> genre_shares(const std::vector<ClickRow>& rows) {
    GenreCounts counts;
    for (const ClickRow& row : rows) count_one(counts, row.genre);
    std::ranges::stable_sort(counts, std::greater{}, &GenreCounts::value_type::second);
    std::vector<GenreShare> shares;
    for (const auto& [genre, count] : counts) {
        shares.push_back({.genre = genre,
                          .count = count,
                          .share = static_cast<double>(count) / static_cast<double>(rows.size())});
    }
    return shares;
}

std::vector<WeeklyClicks> weekly_clicks(const std::vector<ClickRow>& rows,
                                        const std::vector<GenreShare>& genres,
                                        support::UtcTime now) {
    const std::chrono::sys_days first = week_start_of(now - std::chrono::weeks(kWeeks - 1));
    std::vector<WeeklyClicks> weeks;
    for (int i = 0; i < kWeeks; ++i) {
        weeks.push_back({.week_start = support::iso_date(first + std::chrono::weeks(i)),
                         .total = 0,
                         .counts = {}});
    }
    const std::size_t shown = std::min(kWeeklyGenres, genres.size());
    for (const ClickRow& row : rows) {
        const std::optional<support::UtcTime> time = support::time_from_iso(row.clicked_at);
        if (!time) continue;
        const auto week = std::ranges::find(weeks, support::iso_date(week_start_of(*time)),
                                            &WeeklyClicks::week_start);
        if (week == weeks.end()) continue;
        ++week->total;
        if (std::ranges::contains(std::span(genres).first(shown), row.genre, &GenreShare::genre))
            count_one(week->counts, row.genre);
    }
    return weeks;
}

std::vector<OpenedTopic> opened_topics(const std::vector<ClickRow>& rows) {
    std::vector<OpenedTopic> topics;
    std::map<std::string_view, std::size_t> index;
    for (const ClickRow& row : rows) {
        if (!row.title || row.title->empty()) continue;
        const auto [place, is_new] = index.try_emplace(row.key, topics.size());
        if (is_new) topics.push_back({.title = {}, .genre = row.genre, .count = 0});
        OpenedTopic& topic = topics[place->second];
        ++topic.count;
        topic.title = *row.title;
    }
    std::ranges::stable_sort(topics, std::greater{}, &OpenedTopic::count);
    if (topics.size() > kTopTopics) topics.resize(kTopTopics);
    return topics;
}

std::string_view label_of(std::string_view genre) {
    const std::optional<trend::Genre> known = trend::genre_from_id(genre);
    return known ? trend::genre_label(*known) : genre;
}

} // namespace

trend::InterestPrefs load_user_prefs(Database& database, std::string_view user_id) {
    const std::optional<std::string> text =
        database.prepare("SELECT value FROM user_interest WHERE user_id = ?")
            .bind_all(user_id)
            .first([](const Statement& row) { return row.column_text(0); });
    std::optional<trend::InterestPrefs> prefs;
    if (text) prefs = parse_interest_prefs(*text);
    return prefs ? *std::move(prefs) : load_interest_prefs(database);
}

trend::InterestPrefs save_user_prefs(Database& database, std::string_view user_id,
                                     const trend::InterestPrefs& prefs, support::UtcTime at) {
    trend::InterestPrefs saved = trend::without_repeated_keywords(prefs);
    database
        .prepare(
            "INSERT INTO user_interest (user_id, value, updated_at) VALUES (?, ?, ?) "
            "ON CONFLICT(user_id) DO UPDATE SET value = excluded.value, "
            "updated_at = excluded.updated_at")
        .bind_all(user_id, trend::to_json(saved).dump(), support::iso_text(at))
        .run();
    return saved;
}

std::chrono::sys_days week_start_of(support::UtcTime time) {
    const auto day = std::chrono::floor<std::chrono::days>(time);
    return day - (std::chrono::weekday(day) - std::chrono::Monday);
}

Tendency user_tendency(Database& database, std::string_view user_id, support::UtcTime now) {
    const std::vector<ClickRow> rows = read_clicks(database, user_id, now);
    Tendency tendency;
    tendency.total = std::ssize(rows);
    tendency.genres = genre_shares(rows);
    tendency.weekly = weekly_clicks(rows, tendency.genres, now);
    tendency.topics = opened_topics(rows);
    tendency.prefs = load_user_prefs(database, user_id);
    return tendency;
}

Json to_json(const Tendency& tendency) {
    Json genres = Json::array();
    for (const GenreShare& genre : tendency.genres) {
        genres.push_back(Json::object({{"genre", genre.genre},
                                       {"label", label_of(genre.genre)},
                                       {"count", genre.count},
                                       {"share", genre.share}}));
    }
    Json weekly = Json::array();
    for (const WeeklyClicks& week : tendency.weekly) {
        Json counts = Json::object();
        for (const auto& [genre, count] : week.counts) counts.set(genre, count);
        weekly.push_back(Json::object({{"weekStart", week.week_start},
                                       {"total", week.total},
                                       {"counts", std::move(counts)}}));
    }
    Json topics = Json::array();
    for (const OpenedTopic& topic : tendency.topics) {
        topics.push_back(
            Json::object({{"title", topic.title}, {"genre", topic.genre}, {"count", topic.count}}));
    }
    return Json::object({{"total", tendency.total},
                         {"genres", std::move(genres)},
                         {"weekly", std::move(weekly)},
                         {"topics", std::move(topics)},
                         {"prefs", trend::to_json(tendency.prefs)}});
}

} // namespace tendentia::trend_store
