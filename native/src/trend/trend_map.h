// Domain: trend-crawler
#pragma once
// トレンドマップの中身。一覧の各ソースの上位を 1 枚ずつのタイルにし、興味の度合い (0〜1) を付ける
#include "trend/interest.h"
#include "trend/types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::trend {

inline constexpr std::size_t kMapItemsPerSource = 8; // 多すぎると、小さいタイルが画面を埋める

struct MapTile {
    ItemRow row;
    Genre genre = Genre::General;
    std::string source_id;
    std::string source_name;
    double interest = 0; // 0 (薄い) 〜 1 (強い)
    std::vector<std::string> reasons;
};

struct MapGenre {
    Genre genre = Genre::General;
    double weight = 1;
    std::int64_t count = 0;
};

struct TrendMap {
    std::optional<std::string> last_crawled_at;
    InterestPrefs prefs;
    std::vector<MapGenre> genres;
    std::vector<MapTile> tiles; // 興味の強い順
};

// 同じ話題が複数のソースに出ていても、最初の 1 枚にまとめる
[[nodiscard]] TrendMap build_trend_map(const Overview& overview, const InterestPrefs& prefs,
                                       const ClickStats& clicks,
                                       std::size_t per_source = kMapItemsPerSource);

} // namespace tendentia::trend
