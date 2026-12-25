// Domain: trend-crawler
#pragma once
// 前回と比べた順位の動きと、複数のサイトに出ている話題。DB は知らない
#include "trend/types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace tendentia::trend {

using RankByKey = std::map<std::string, std::int64_t, std::less<>>;

// previous が無ければ (そのソースの初回) unknown。前回に無かった話題は new
[[nodiscard]] Movement movement_of(std::int64_t rank, std::string_view key,
                                   const RankByKey* previous);

struct KeyedItem {
    std::int64_t rank = 0;
    std::string title;
    std::string key;
};

// 同じ話題が 2 度出たら、上の順位を採る
[[nodiscard]] RankByKey rank_by_key(std::span<const KeyedItem> items);

struct CrossHitInput {
    std::string source_id;
    std::string site; // ホスト名。同じサイトの分類違いは、話題の広がりに数えない
    std::string name;
    Genre genre = Genre::General;
    std::vector<KeyedItem> items;
};

inline constexpr std::size_t kMaxCrossHits = 20;

// 出ているソースの多い順、同じなら最も高い順位の順
[[nodiscard]] std::vector<CrossHit> find_cross_hits(std::span<const CrossHitInput> inputs,
                                                    std::size_t limit = kMaxCrossHits);

} // namespace tendentia::trend
