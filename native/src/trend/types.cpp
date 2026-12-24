// Domain: trend-crawler
#include "trend/types.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace tendentia::trend {
namespace {

constexpr std::array<std::string_view, kGenreCount> kGenreIds{
    "general", "youth",      "news",          "stock",   "tech",  "ai",
    "gadget",  "game",       "anime",         "manga",   "novel", "book",
    "music",   "celebrity",  "entertainment", "fashion", "drink", "packaged_food",
    "food",    "restaurant", "meme",          "app",     "life",  "global"};

constexpr std::array<std::string_view, kGenreCount> kGenreLabels{"総合 (検索・閲覧)",
                                                                 "若者 (Z世代)",
                                                                 "ニュース・社会",
                                                                 "株価・マーケット",
                                                                 "IT",
                                                                 "AI",
                                                                 "ガジェット",
                                                                 "ゲーム",
                                                                 "アニメ",
                                                                 "マンガ",
                                                                 "小説",
                                                                 "本",
                                                                 "音楽",
                                                                 "芸能",
                                                                 "エンタメ",
                                                                 "ファッション",
                                                                 "飲料",
                                                                 "レトルト・加工食品",
                                                                 "食品",
                                                                 "レストラン・外食",
                                                                 "ネットミーム",
                                                                 "アプリ",
                                                                 "暮らし・知識",
                                                                 "海外"};

constexpr std::array<std::string_view, 7> kSourceKindIds{
    "rss",           "apple_top", "wikipedia_top", "anilist_anime",
    "anilist_manga", "hn_top",    "narou_ranking"};

template <class Value>
std::optional<Value> value_from_id(std::span<const std::string_view> ids, std::string_view id) {
    const auto found = std::ranges::find(ids, id);
    if (found == ids.end()) return std::nullopt;
    return static_cast<Value>(std::distance(ids.begin(), found));
}

} // namespace

const std::array<Genre, kGenreCount>& all_genres() {
    static constexpr std::array<Genre, kGenreCount> kAll = [] {
        std::array<Genre, kGenreCount> genres{};
        for (std::size_t i = 0; i < kGenreCount; ++i) genres.at(i) = static_cast<Genre>(i);
        return genres;
    }();
    return kAll;
}

std::span<const std::string_view> genre_ids() { return kGenreIds; }
std::string_view genre_id(Genre genre) { return kGenreIds.at(std::to_underlying(genre)); }
std::string_view genre_label(Genre genre) { return kGenreLabels.at(std::to_underlying(genre)); }
std::optional<Genre> genre_from_id(std::string_view id) {
    return value_from_id<Genre>(kGenreIds, id);
}

std::span<const std::string_view> source_kind_ids() { return kSourceKindIds; }
std::string_view source_kind_id(SourceKind kind) {
    return kSourceKindIds.at(std::to_underlying(kind));
}
std::optional<SourceKind> source_kind_from_id(std::string_view id) {
    return value_from_id<SourceKind>(kSourceKindIds, id);
}

} // namespace tendentia::trend
