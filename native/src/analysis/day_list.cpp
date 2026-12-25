// Domain: trend-analysis
#include "analysis/day_list.h"

#include "trend/crawler_config.h"
#include "trend/trend_key.h"
#include "trend_store/settings.h"

#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <chrono>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace tendentia::analysis {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;

constexpr std::chrono::hours kFreshFor{24};

// 題名がそのまま話題の名前になる取得元か。残りは見出しが並ぶ
bool lists_names(const trend::Source& source) {
    switch (source.kind) {
        case trend::SourceKind::AppleTop:
        case trend::SourceKind::WikipediaTop:
        case trend::SourceKind::AnilistAnime:
        case trend::SourceKind::AnilistManga:
        case trend::SourceKind::NarouRanking: return true;
        case trend::SourceKind::HackerNewsTop: return false;
        case trend::SourceKind::Rss: break;
    }
    return portus::web::net::host_name_of(source.url).starts_with("trends.google.");
}

// 名前に書いてある検索の言葉。その取得元のどの見出しにも出るので、話題にしない
void add_search_words(const trend::Source& source, WordSet& words) {
    constexpr std::string_view kOpen = "「";
    constexpr std::string_view kClose = "」";
    const std::size_t open = source.name.find(kOpen);
    const std::size_t close = source.name.find(kClose);
    if (open == std::string::npos || close == std::string::npos || close < open) return;
    const std::string written =
        source.name.substr(open + kOpen.size(), close - open - kOpen.size());
    for (const Term& term : terms_in(written)) words.insert(term.key);
}

struct SourceFacts {
    std::string site;
    bool is_name = false;
    bool is_news_search = false; // 媒体が 1 件ごとに違い、題名の終わりに書いてある
};

SourceFacts facts_of(const trend::Source& source) {
    const std::string host = portus::web::net::host_name_of(source.url);
    return {.site = host.empty() ? source.id : host,
            .is_name = lists_names(source),
            .is_news_search = host == "news.google.com"};
}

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
    Headline headline = split_publisher(entry.title);
    entry.title = std::move(headline.text);
    if (facts.is_news_search && headline.publisher)
        entry.site = trend::trend_key(*headline.publisher);
    return entry;
}

} // namespace

std::optional<DayList> read_day_list(Database& trends, TrendDay day, support::UtcTime now) {
    const std::optional<support::UtcTime> observed_at = first_full_crawl(trends, day);
    if (!observed_at || now - *observed_at < kCrawlSettles) return std::nullopt;
    const support::Expected<trend::CrawlerConfig> config = trend_store::load_crawler_config(trends);
    if (!config) throw std::runtime_error(config.error().message);

    DayList list{.observed_at = *observed_at, .source_ids = {}, .entries = {}, .common_words = {}};
    std::map<std::string, SourceFacts> facts;
    for (const trend::Source& source : config->sources) {
        facts.emplace(source.id, facts_of(source));
        add_search_words(source, list.common_words);
    }
    Statement items = trends.prepare(
        "SELECT rank, title, metric FROM trend_items WHERE snapshot_id = ? ORDER BY rank");
    for (const SnapshotId& snapshot : snapshots_at(trends, *observed_at)) {
        list.source_ids.insert(snapshot.source_id);
        const auto known = facts.find(snapshot.source_id);
        // 設定から消えた取得元は、見出しとして扱う
        const SourceFacts source =
            known == facts.end() ? SourceFacts{.site = snapshot.source_id} : known->second;
        items.bind_all(snapshot.id).for_each([&](const Statement& row) {
            list.entries.push_back(entry_of(row, snapshot, source));
        });
    }
    return list;
}

std::optional<TrendDay> first_recorded_day(Database& trends) {
    std::optional<std::string> first;
    trends.prepare("SELECT MIN(fetched_at) FROM trend_snapshots WHERE ok = 1")
        .for_each([&](const Statement& row) { first = row.column_optional<std::string>(0); });
    const auto time = first ? support::time_from_iso(*first) : std::nullopt;
    return time ? std::optional(trend_day_of(*time)) : std::nullopt;
}

} // namespace tendentia::analysis
