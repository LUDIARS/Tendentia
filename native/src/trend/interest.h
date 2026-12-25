// Domain: trend-crawler
#pragma once
// トレンドマップの「興味の度合い」。DB は知らない
//   興味 = 自分で決めた興味 (ジャンルの強さ、気になる言葉) × 開いた記録から学んだ興味
//          × トレンドの強さ (順位、新登場、急上昇、複数のサイトでの一致)
#include "trend/types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tendentia::trend {

struct InterestPrefs {
    std::vector<std::pair<Genre, double>> genre_weights; // 0 (ほぼ無い) 〜 3。書いた順。無ければ 1
    std::vector<std::string> keywords;                   // 題名に含まれていると大きくする

    bool operator==(const InterestPrefs&) const = default;
};

struct ClickStats {
    std::int64_t total = 0;
    std::map<std::string, std::int64_t, std::less<>> by_genre; // ジャンルの id
    std::map<std::string, std::int64_t, std::less<>> by_key;
};

struct InterestInput {
    std::string key;   // 保存した時の比較キー。開いた回数を引く
    std::string title; // 気になる言葉を探す
    Genre genre = Genre::General;
    std::int64_t rank = 0;
    std::size_t items_in_source = 0; // そのソースで並んでいる件数
    MovementStatus movement = MovementStatus::Unknown;
    bool is_cross_hit = false;
};

struct InterestScore {
    double score = 0;
    std::vector<std::string> reasons; // 大きくした理由。画面に出す
};

[[nodiscard]] double genre_weight(const InterestPrefs& prefs, Genre genre);
// 題名に含まれる言葉。どちらも比較キーに直して比べる
[[nodiscard]] std::vector<std::string> matched_keywords(std::string_view title,
                                                        std::span<const std::string> keywords);
[[nodiscard]] double trend_strength(const InterestInput& input);
[[nodiscard]] InterestScore score_interest(const InterestInput& input, const InterestPrefs& prefs,
                                           const ClickStats& clicks);
// 対数で 0〜1 に並べ直す。全部同じなら 0.5
[[nodiscard]] std::vector<double> normalize_scores(std::span<const double> scores);

} // namespace tendentia::trend
