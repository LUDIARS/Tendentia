// Domain: trend-analysis
#include "analysis/day_list.h"

#include "analysis/private_text.h"

#include <chrono>
#include <utility>

namespace tendentia::analysis {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;

constexpr std::chrono::hours kFreshFor{24};

// その日の中で、24 時間に取れた取得元の半分以上がそろった、最初の巡回
std::optional<support::UtcTime> first_full_crawl(Database& trends, TrendDay day) {
    std::optional<std::string> found;
    trends
        .prepare(
            "SELECT s.fetched_at FROM trend_snapshots s WHERE s.ok = 1 AND s.fetched_at >= ?1 AND "
            "s.fetched_at < ?2 GROUP BY s.fetched_at HAVING COUNT(DISTINCT s.source_id) * 2 >= "
            "(SELECT COUNT(DISTINCT p.source_id) FROM trend_snapshots p WHERE p.ok = 1 AND "
            "p.fetched_at >= ?3 AND p.fetched_at < ?2) ORDER BY s.fetched_at LIMIT 1")
        .bind_all(support::iso_text(start_of(day)),
                  support::iso_text(start_of(day + std::chrono::days(1))),
                  support::iso_text(start_of(day) - kFreshFor))
        .for_each([&](const Statement& row) { found = row.column_text(0); });
    return found ? support::time_from_iso(*found) : std::nullopt;
}

struct SnapshotId {
    std::int64_t id = 0;
    std::string source_id;
    trend::Genre genre = trend::Genre::General;
};

// 取得元ごとの、その時点で最新の成功した取得
std::vector<SnapshotId> snapshots_at(Database& trends, support::UtcTime at) {
    std::vector<SnapshotId> snapshots;
    trends
        .prepare(
            "SELECT MAX(id), source_id, genre FROM trend_snapshots WHERE ok = 1 "
            "AND fetched_at <= ? AND fetched_at > ? GROUP BY source_id ORDER BY source_id")
        .bind_all(support::iso_text(at), support::iso_text(at - kFreshFor))
        .for_each([&](const Statement& row) {
            snapshots.push_back(
                {.id = row.column_int64(0),
                 .source_id = row.column_text(1),
                 .genre =
                     trend::genre_from_id(row.column_text(2)).value_or(trend::Genre::General)});
        });
    return snapshots;
}

ListedEntry entry_of(const Statement& row, const SnapshotId& snapshot, const SourceFacts& facts) {
    ListedEntry entry{.source_id = snapshot.source_id,
                      .site = facts.site,
                      .genre = snapshot.genre,
                      .is_name = facts.is_name,
                      .rank = row.column_int64(0),
                      .title = row.column_text(1),
                      .amount = std::nullopt};
    if (facts.is_name) {
        if (const auto metric = row.column_optional<std::string>(2))
            entry.amount = amount_in(*metric);
        return entry;
    }
    PlacedHeadline placed = place_headline(entry.title, facts);
    entry.title = std::move(placed.text);
    entry.site = std::move(placed.site);
    return entry;
}

} // namespace

std::optional<DayList> read_day_list(Database& trends, const SourceBook& sources, TrendDay day,
                                     support::UtcTime now) {
    const std::optional<support::UtcTime> observed_at = first_full_crawl(trends, day);
    if (!observed_at || now - *observed_at < kCrawlSettles) return std::nullopt;
    DayList list{.observed_at = *observed_at, .source_ids = {}, .entries = {}};
    Statement items = trends.prepare(
        "SELECT rank, title, metric FROM trend_items WHERE snapshot_id = ? ORDER BY rank");
    for (const SnapshotId& snapshot : snapshots_at(trends, *observed_at)) {
        list.source_ids.insert(snapshot.source_id);
        const SourceFacts facts = sources.facts(snapshot.source_id);
        items.bind_all(snapshot.id).for_each([&](const Statement& row) {
            list.entries.push_back(entry_of(row, snapshot, facts));
        });
    }
    return list;
}

// 同じ見出しが何度も取れていても、媒体ごとに最初の 1 回だけを数える
std::vector<Mention> read_mentions(Database& trends, const SourceBook& sources,
                                   support::UtcTime since, support::UtcTime until) {
    std::vector<Mention> mentions;
    trends
        .prepare(
            "SELECT s.source_id, s.genre, i.title, MIN(s.fetched_at) FROM trend_items i "
            "JOIN trend_snapshots s ON s.id = i.snapshot_id WHERE s.ok = 1 AND s.fetched_at >= ? "
            "AND s.fetched_at <= ? GROUP BY s.source_id, i.item_key ORDER BY 4, 1, i.rank")
        .bind_all(support::iso_text(since), support::iso_text(until))
        .for_each([&](const Statement& row) {
            const SourceFacts facts = sources.facts(row.column_text(0));
            if (facts.is_name || facts.is_user_posts) return;
            const auto at = support::time_from_iso(row.column_text(3));
            PlacedHeadline placed = place_headline(row.column_text(2), facts);
            if (!at || has_personal_mark(placed.text)) return;
            mentions.push_back(
                {.text = std::move(placed.text),
                 .site = std::move(placed.site),
                 .site_name = std::move(placed.site_name),
                 .genre = trend::genre_from_id(row.column_text(1)).value_or(trend::Genre::General),
                 .at = *at});
        });
    return mentions;
}

std::optional<TrendDay> first_recorded_day(Database& trends) {
    std::optional<std::string> first;
    trends.prepare("SELECT MIN(fetched_at) FROM trend_snapshots WHERE ok = 1")
        .for_each([&](const Statement& row) { first = row.column_optional<std::string>(0); });
    const auto time = first ? support::time_from_iso(*first) : std::nullopt;
    return time ? std::optional(trend_day_of(*time)) : std::nullopt;
}

} // namespace tendentia::analysis
