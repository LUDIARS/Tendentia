// Domain: trend-crawler
#include "trend/highlights.h"

#include <algorithm>
#include <map>
#include <tuple>
#include <utility>

namespace tendentia::trend {
namespace {

constexpr std::int64_t kMinUpDelta = 3;

struct Scored {
    Highlight highlight;
    int score = 0;
};

std::vector<HighlightReason> reasons_of(const ItemRow& row, bool is_cross) {
    std::vector<HighlightReason> reasons;
    if (is_cross) reasons.push_back(HighlightReason::Cross);
    if (row.movement.status == MovementStatus::New) reasons.push_back(HighlightReason::New);
    if (row.movement.status == MovementStatus::Up &&
        row.movement.delta.value_or(0) >= kMinUpDelta) {
        reasons.push_back(HighlightReason::Up);
    }
    return reasons;
}

int score_of(std::span<const HighlightReason> reasons) {
    int score = 0;
    for (const HighlightReason reason : reasons) {
        switch (reason) {
            case HighlightReason::Cross: score += 3; break;
            case HighlightReason::New: score += 2; break;
            case HighlightReason::Up: score += 1; break;
        }
    }
    return score;
}

bool is_stronger(const Scored& a, const Scored& b) {
    return std::tuple(b.score, a.highlight.rank) < std::tuple(a.score, b.highlight.rank);
}

} // namespace

std::vector<Highlight> pick_highlights(std::span<const SourceRanking> sources,
                                       const std::set<std::string, std::less<>>& cross_keys,
                                       std::size_t limit) {
    std::vector<Scored> candidates; // 見つけた順
    std::map<std::string_view, std::size_t> index;
    for (const SourceRanking& ranking : sources) {
        for (const ItemRow& row : ranking.items) {
            std::vector<HighlightReason> reasons = reasons_of(row, cross_keys.contains(row.key));
            if (reasons.empty()) continue;
            const int score = score_of(reasons);
            Scored found{.highlight = {.title = row.item.title,
                                       .url = row.item.url,
                                       .source_name = ranking.source.name,
                                       .rank = row.item.rank,
                                       .reasons = std::move(reasons)},
                         .score = score};
            const auto [place, is_new] = index.try_emplace(row.key, candidates.size());
            if (is_new) {
                candidates.push_back(std::move(found));
            } else if (is_stronger(found, candidates[place->second])) {
                candidates[place->second] = std::move(found);
            }
        }
    }
    std::ranges::stable_sort(candidates, is_stronger);
    std::vector<Highlight> picked;
    for (Scored& candidate : candidates) {
        if (picked.size() == limit) break;
        picked.push_back(std::move(candidate.highlight));
    }
    return picked;
}

} // namespace tendentia::trend
