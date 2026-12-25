// Domain: trend-crawler
#include "trend/interest.h"

#include "trend/trend_key.h"

#include <portus/json.hpp>

#include <algorithm>
#include <cmath>

namespace tendentia::trend {
namespace {

constexpr std::int64_t kMinClicksToLearn =
    3;                                   // 開いた回数がこれより少ないうちは、ジャンルを学ばない
constexpr double kMinGenreWeight = 0.15; // 興味が 0 のジャンルも消さない
constexpr double kMaxGenreWeight = 3;
constexpr double kOftenOpenedShare = 0.2;

std::string joined(std::span<const std::string> words, std::string_view separator) {
    std::string out;
    for (const std::string& word : words) {
        if (&word != words.data()) out += separator;
        out += word;
    }
    return out;
}

double clicks_of(const std::map<std::string, std::int64_t, std::less<>>& counts,
                 std::string_view name) {
    const auto found = counts.find(name);
    return found == counts.end() ? 0 : static_cast<double>(found->second);
}

} // namespace

double genre_weight(const InterestPrefs& prefs, Genre genre) {
    const auto found =
        std::ranges::find(prefs.genre_weights, genre, &std::pair<Genre, double>::first);
    if (found == prefs.genre_weights.end() || !std::isfinite(found->second)) return 1;
    return std::clamp(found->second, 0.0, kMaxGenreWeight);
}

std::vector<std::string> matched_keywords(std::string_view title,
                                          std::span<const std::string> keywords) {
    std::vector<std::string> matched;
    if (keywords.empty()) return matched;
    // 保存したキーは使わない。キーの作り方が変わる前の行でも、今の作り方で比べる (Node 版と同じ)
    const std::string title_key = trend_key(title);
    for (const std::string& keyword : keywords) {
        const std::string needle = trend_key(keyword);
        if (!needle.empty() && title_key.contains(needle)) matched.push_back(keyword);
    }
    return matched;
}

double trend_strength(const InterestInput& input) {
    const double span =
        input.items_in_source > 2 ? static_cast<double>(input.items_in_source - 1) : 1.0;
    double strength = 1 - 0.5 * std::min(1.0, static_cast<double>(input.rank - 1) / span);
    if (input.movement == MovementStatus::New) strength += 0.2;
    if (input.movement == MovementStatus::Up) strength += 0.1;
    if (input.is_cross_hit) strength += 0.3;
    return strength;
}

InterestScore score_interest(const InterestInput& input, const InterestPrefs& prefs,
                             const ClickStats& clicks) {
    InterestScore result;
    const double weight = genre_weight(prefs, input.genre);
    if (weight != 1) result.reasons.push_back("ジャンルの興味 ×" + portus::Json(weight).dump());

    const std::vector<std::string> keywords = matched_keywords(input.title, prefs.keywords);
    constexpr std::size_t kMaxCountedKeywords = 2;
    const double keyword_boost =
        1 + 0.8 * static_cast<double>(std::min(kMaxCountedKeywords, keywords.size()));
    if (!keywords.empty())
        result.reasons.push_back("気になる言葉「" + joined(keywords, "」「") + "」");

    double affinity = 1;
    if (clicks.total >= kMinClicksToLearn) {
        const double share =
            clicks_of(clicks.by_genre, genre_id(input.genre)) / static_cast<double>(clicks.total);
        affinity = 1 + 1.2 * share;
        if (share >= kOftenOpenedShare) result.reasons.emplace_back("よく開くジャンル");
    }
    const bool is_opened = clicks_of(clicks.by_key, input.key) > 0;
    if (is_opened) result.reasons.emplace_back("開いたことがある話題");

    const double strength = trend_strength(input);
    if (input.movement == MovementStatus::New) result.reasons.emplace_back("新登場");
    if (input.is_cross_hit) result.reasons.emplace_back("複数のサイトで話題");

    // 掛ける順は Node 版と同じ (順が違うと最後の桁が変わる)
    result.score = std::max(kMinGenreWeight, weight) * keyword_boost * affinity *
                   (is_opened ? 1.3 : 1.0) * strength;
    return result;
}

std::vector<double> normalize_scores(std::span<const double> scores) {
    constexpr double kSmallestScore = 1e-6;
    constexpr double kSameWidth = 1e-9;
    if (scores.empty()) return {};
    std::vector<double> values;
    values.reserve(scores.size());
    for (const double score : scores) values.push_back(std::log(std::max(score, kSmallestScore)));
    const auto [lowest, highest] = std::ranges::minmax(values);
    for (double& value : values)
        value = highest - lowest < kSameWidth ? 0.5 : (value - lowest) / (highest - lowest);
    return values;
}

} // namespace tendentia::trend
