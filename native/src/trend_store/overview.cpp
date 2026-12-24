// Domain: trend-crawler
#include "trend_store/overview.h"

#include "trend/highlights.h"
#include "trend/movement.h"
#include "trend/trend_key.h"
#include "trend_store/snapshots.h"

#include <portus/web/net/web_url.hpp>

#include <set>
#include <utility>

namespace tendentia::trend_store {
namespace {

using lapilli::sqlite::Database;

// 比べるときは題名から作り直したキーを使う (Node
// 版と同じ。保存されたキーは、作り方が古いことがある)
std::vector<trend::KeyedItem> keyed_items(const std::vector<StoredItem>& items) {
    std::vector<trend::KeyedItem> keyed;
    keyed.reserve(items.size());
    for (const StoredItem& stored : items) {
        keyed.push_back({.rank = stored.item.rank,
                         .title = stored.item.title,
                         .key = trend::trend_key(stored.item.title)});
    }
    return keyed;
}

trend::SourceRanking build_ranking(Database& database, const trend::Source& source) {
    trend::SourceRanking ranking{
        .source = source, .fetched_at = std::nullopt, .error = std::nullopt, .items = {}};
    // 最新の巡回が失敗していれば、項目は前回に成功した分のまま、失敗の内容だけを載せる
    if (const auto attempt = latest_attempt(database, source.id); attempt && !attempt->is_ok)
        ranking.error = attempt->error.value_or("取得に失敗しました");

    std::vector<StoredSnapshot> snapshots = latest_ok_snapshots(database, source.id, 2);
    if (snapshots.empty()) return ranking;
    std::optional<trend::RankByKey> previous;
    if (snapshots.size() > 1) previous = trend::rank_by_key(keyed_items(snapshots[1].items));
    const auto first_seen = first_seen_by_key(database, source.id);

    StoredSnapshot& current = snapshots.front();
    ranking.fetched_at = current.fetched_at;
    for (StoredItem& stored : current.items) {
        const auto seen = first_seen.find(stored.key);
        trend::ItemRow row{.item = std::move(stored.item),
                           .key = std::move(stored.key),
                           .movement = {},
                           .first_seen_at = std::nullopt};
        row.movement = trend::movement_of(row.item.rank, row.key, previous ? &*previous : nullptr);
        if (seen != first_seen.end()) row.first_seen_at = seen->second;
        ranking.items.push_back(std::move(row));
    }
    return ranking;
}

std::string site_of(const std::string& url) {
    std::string host = portus::web::net::host_name_of(url);
    return host.empty() ? url : host;
}

std::vector<trend::CrossHit> cross_hits_of(const std::vector<trend::SourceRanking>& rankings) {
    std::vector<trend::CrossHitInput> inputs;
    for (const trend::SourceRanking& ranking : rankings) {
        trend::CrossHitInput input{.source_id = ranking.source.id,
                                   .site = site_of(ranking.source.url),
                                   .name = ranking.source.name,
                                   .genre = ranking.source.genre,
                                   .items = {}};
        for (const trend::ItemRow& row : ranking.items) {
            input.items.push_back({.rank = row.item.rank,
                                   .title = row.item.title,
                                   .key = trend::trend_key(row.item.title)});
        }
        inputs.push_back(std::move(input));
    }
    return trend::find_cross_hits(inputs);
}

} // namespace

trend::Overview build_overview(Database& database, const trend::CrawlerConfig& config) {
    std::vector<trend::SourceRanking> rankings;
    for (const trend::Source& source : config.sources) {
        if (source.is_enabled) rankings.push_back(build_ranking(database, source));
    }
    trend::Overview overview{.last_crawled_at = last_crawled_at(database),
                             .cross_hits = cross_hits_of(rankings),
                             .genres = {}};
    std::set<std::string, std::less<>> cross_keys;
    for (const trend::CrossHit& hit : overview.cross_hits) cross_keys.insert(hit.key);

    for (const trend::Genre genre : trend::all_genres()) {
        trend::GenreRanking group{.genre = genre, .highlights = {}, .sources = {}};
        for (trend::SourceRanking& ranking : rankings) {
            if (ranking.source.genre == genre) group.sources.push_back(std::move(ranking));
        }
        if (group.sources.empty()) continue;
        group.highlights = trend::pick_highlights(group.sources, cross_keys);
        overview.genres.push_back(std::move(group));
    }
    return overview;
}

} // namespace tendentia::trend_store
