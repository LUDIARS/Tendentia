// Domain: trend-crawler
#include "trend/view_json.h"

#include "trend/interest_shape.h"

#include <string_view>
#include <utility>

namespace tendentia::trend {
namespace {

using portus::Json;

template <class Value>
Json or_null(const std::optional<Value>& value) {
    return value ? Json(*value) : Json();
}

template <class Items, class Convert>
Json list(const Items& items, Convert convert) {
    Json::Array out;
    out.reserve(items.size());
    for (const auto& item : items) out.push_back(convert(item));
    return out;
}

std::string_view status_id(MovementStatus status) {
    switch (status) {
        case MovementStatus::New: return "new";
        case MovementStatus::Up: return "up";
        case MovementStatus::Down: return "down";
        case MovementStatus::Same: return "same";
        case MovementStatus::Unknown: break;
    }
    return "unknown";
}

Json reason_json(HighlightReason reason) {
    switch (reason) {
        case HighlightReason::Cross: return "cross";
        case HighlightReason::New: return "new";
        case HighlightReason::Up: break;
    }
    return "up";
}

Json movement_json(const Movement& movement) {
    return Json::object(
        {{"status", status_id(movement.status)}, {"delta", or_null(movement.delta)}});
}

Json item_json(const ItemRow& row) {
    return Json::object({{"rank", row.item.rank},
                         {"title", row.item.title},
                         {"subtitle", or_null(row.item.subtitle)},
                         {"url", or_null(row.item.url)},
                         {"metric", or_null(row.item.metric)},
                         {"key", row.key},
                         {"movement", movement_json(row.movement)},
                         {"firstSeenAt", or_null(row.first_seen_at)}});
}

Json ranking_json(const SourceRanking& ranking) {
    return Json::object({{"sourceId", ranking.source.id},
                         {"name", ranking.source.name},
                         {"kind", source_kind_id(ranking.source.kind)},
                         {"url", ranking.source.url},
                         {"fetchedAt", or_null(ranking.fetched_at)},
                         {"error", or_null(ranking.error)},
                         {"items", list(ranking.items, item_json)}});
}

Json highlight_json(const Highlight& highlight) {
    return Json::object({{"title", highlight.title},
                         {"url", or_null(highlight.url)},
                         {"sourceName", highlight.source_name},
                         {"rank", highlight.rank},
                         {"reasons", list(highlight.reasons, reason_json)}});
}

Json genre_json(const GenreRanking& genre) {
    return Json::object({{"genre", genre_id(genre.genre)},
                         {"label", genre_label(genre.genre)},
                         {"highlights", list(genre.highlights, highlight_json)},
                         {"sources", list(genre.sources, ranking_json)}});
}

Json cross_source_json(const CrossHitSource& source) {
    return Json::object({{"sourceId", source.source_id},
                         {"name", source.name},
                         {"genre", genre_id(source.genre)},
                         {"rank", source.rank}});
}

Json cross_hit_json(const CrossHit& hit) {
    return Json::object({{"key", hit.key},
                         {"title", hit.title},
                         {"sources", list(hit.sources, cross_source_json)}});
}

Json map_genre_json(const MapGenre& genre) {
    return Json::object({{"genre", genre_id(genre.genre)},
                         {"label", genre_label(genre.genre)},
                         {"weight", genre.weight},
                         {"count", genre.count}});
}

Json tile_json(const MapTile& tile) {
    return Json::object(
        {{"key", tile.row.key},
         {"title", tile.row.item.title},
         {"subtitle", or_null(tile.row.item.subtitle)},
         {"url", or_null(tile.row.item.url)},
         {"metric", or_null(tile.row.item.metric)},
         {"genre", genre_id(tile.genre)},
         {"sourceId", tile.source_id},
         {"sourceName", tile.source_name},
         {"rank", tile.row.item.rank},
         {"movement", movement_json(tile.row.movement)},
         {"reasons", list(tile.reasons, [](const std::string& text) { return Json(text); })},
         {"interest", tile.interest}});
}

} // namespace

Json to_json(const Overview& overview) {
    return Json::object({{"lastCrawledAt", or_null(overview.last_crawled_at)},
                         {"crossHits", list(overview.cross_hits, cross_hit_json)},
                         {"genres", list(overview.genres, genre_json)}});
}

Json to_json(const TrendMap& map) {
    return Json::object({{"lastCrawledAt", or_null(map.last_crawled_at)},
                         {"prefs", to_json(map.prefs)},
                         {"genres", list(map.genres, map_genre_json)},
                         {"tiles", list(map.tiles, tile_json)}});
}

} // namespace tendentia::trend
