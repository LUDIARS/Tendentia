// Domain: trend-crawler
#pragma once
// ジャンルごとの注目を、決まった式で選ぶ (LLM は使わない)。DB は知らない
//   候補: 複数のサイトで話題 (cross)、新登場 (new)、3 位以上の急上昇 (up)
//   並べ方: 理由の重み (3 / 2 / 1) の合計、同じなら順位の高い順。同じ話題は 1 つにまとめる
#include "trend/types.h"

#include <cstddef>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace tendentia::trend {

inline constexpr std::size_t kHighlightsPerGenre = 3;

[[nodiscard]] std::vector<Highlight> pick_highlights(
    std::span<const SourceRanking> sources, const std::set<std::string, std::less<>>& cross_keys,
    std::size_t limit = kHighlightsPerGenre);

} // namespace tendentia::trend
