// Domain: trend-crawler
#include "trend/trend_map.h"

#include <algorithm>
#include <set>
#include <utility>

namespace tendentia::trend {
namespace {

struct Draft {
    std::vector<MapTile> tiles;
    std::vector<double> scores; // tiles と同じ順
};

Draft draft_tiles(const Overview& overview, const InterestPrefs& prefs, const ClickStats& clicks,
                  std::size_t per_source) {
    std::set<std::string_view> cross_keys;
    for (const CrossHit& hit : overview.cross_hits) cross_keys.insert(hit.key);

    Draft draft;
    std::set<std::string_view> seen;
    for (const GenreRanking& genre : overview.genres) {
        for (const SourceRanking& ranking : genre.sources) {
            const std::size_t shown = std::min(per_source, ranking.items.size());
            for (const ItemRow& row : std::span(ranking.items).first(shown)) {
                if (!seen.insert(row.key).second) continue;
                InterestScore scored =
                    score_interest({.key = row.key,
                                    .title = row.item.title,
                                    .genre = genre.genre,
                                    .rank = row.item.rank,
                                    .items_in_source = shown,
                                    .movement = row.movement.status,
                                    .is_cross_hit = cross_keys.contains(row.key)},
                                   prefs, clicks);
                draft.scores.push_back(scored.score);
                draft.tiles.push_back({.row = row,
                                       .genre = genre.genre,
                                       .source_id = ranking.source.id,
                                       .source_name = ranking.source.name,
                                       .interest = 0,
                                       .reasons = std::move(scored.reasons)});
            }
        }
    }
    return draft;
}

} // namespace

TrendMap build_trend_map(const Overview& overview, const InterestPrefs& prefs,
                         const ClickStats& clicks, std::size_t per_source) {
    Draft draft = draft_tiles(overview, prefs, clicks, per_source);
    const std::vector<double> interests = normalize_scores(draft.scores);
    for (std::size_t i = 0; i < draft.tiles.size(); ++i) draft.tiles[i].interest = interests[i];
    std::ranges::stable_sort(draft.tiles, std::greater{}, &MapTile::interest);

    TrendMap map{.last_crawled_at = overview.last_crawled_at,
                 .prefs = prefs,
                 .genres = {},
                 .tiles = std::move(draft.tiles)};
    for (const GenreRanking& ranking : overview.genres) {
        map.genres.push_back(
            {.genre = ranking.genre,
             .weight = genre_weight(prefs, ranking.genre),
             .count = std::ranges::count(map.tiles, ranking.genre, &MapTile::genre)});
    }
    return map;
}

} // namespace tendentia::trend
