// Domain: trend-crawler
#include "trend/movement.h"

#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <set>
#include <tuple>
#include <utility>

namespace tendentia::trend {
namespace {

// 1 文字のキーは別の話題どうしが偶然に一致しやすいので、比べない。
//   長さは JavaScript と同じ UTF-16 の単位なので、4 バイトの文字は 1 文字でも足りる
bool is_long_enough(std::string_view key) {
    if (key.empty()) return false;
    const std::size_t first = portus::web::js::char_at(key, 0).bytes;
    constexpr std::size_t kTwoUnitBytes = 4;
    return first == kTwoUnitBytes || first < key.size();
}

struct Candidate {
    CrossHit hit;
    std::set<std::string> sites;
    std::int64_t best_rank = 0;
};

void add_hit(Candidate& candidate, const CrossHitInput& input, std::int64_t rank) {
    candidate.best_rank =
        candidate.hit.sources.empty() ? rank : std::min(candidate.best_rank, rank);
    candidate.hit.sources.push_back(
        {.source_id = input.source_id, .name = input.name, .genre = input.genre, .rank = rank});
    candidate.sites.insert(input.site);
}

std::vector<Candidate> collect(std::span<const CrossHitInput> inputs) {
    std::vector<Candidate> candidates; // 見つけた順
    std::map<std::string, std::size_t, std::less<>> index;
    for (const CrossHitInput& input : inputs) {
        std::set<std::string_view> seen;
        for (const KeyedItem& item : input.items) {
            if (!is_long_enough(item.key) || !seen.insert(item.key).second) continue;
            const auto [place, is_new] = index.try_emplace(item.key, candidates.size());
            if (is_new) {
                candidates.push_back(
                    {.hit = {.key = item.key, .title = item.title, .sources = {}}, .sites = {}});
            }
            add_hit(candidates[place->second], input, item.rank);
        }
    }
    return candidates;
}

} // namespace

Movement movement_of(std::int64_t rank, std::string_view key, const RankByKey* previous) {
    if (previous == nullptr) return {.status = MovementStatus::Unknown, .delta = std::nullopt};
    const auto before = previous->find(key);
    if (before == previous->end()) return {.status = MovementStatus::New, .delta = std::nullopt};
    const std::int64_t delta = before->second - rank;
    if (delta > 0) return {.status = MovementStatus::Up, .delta = delta};
    if (delta < 0) return {.status = MovementStatus::Down, .delta = delta};
    return {.status = MovementStatus::Same, .delta = 0};
}

RankByKey rank_by_key(std::span<const KeyedItem> items) {
    RankByKey ranks;
    for (const KeyedItem& item : items) {
        const auto [place, is_new] = ranks.try_emplace(item.key, item.rank);
        if (!is_new) place->second = std::min(place->second, item.rank);
    }
    return ranks;
}

std::vector<CrossHit> find_cross_hits(std::span<const CrossHitInput> inputs, std::size_t limit) {
    std::vector<Candidate> candidates = collect(inputs);
    std::erase_if(candidates,
                  [](const Candidate& candidate) { return candidate.sites.size() < 2; });
    std::ranges::stable_sort(candidates, [](const Candidate& a, const Candidate& b) {
        return std::tuple(b.hit.sources.size(), a.best_rank) <
               std::tuple(a.hit.sources.size(), b.best_rank);
    });
    std::vector<CrossHit> hits;
    for (Candidate& candidate : candidates) {
        if (hits.size() == limit) break;
        hits.push_back(std::move(candidate.hit));
    }
    return hits;
}

} // namespace tendentia::trend
