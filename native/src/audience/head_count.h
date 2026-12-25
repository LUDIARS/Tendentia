// Domain: trend-analysis
#pragma once
// 母数。X で声を出した人と、目にした人を、投稿の数から見積もる
#include "audience/range.h"
#include "support/expected.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace tendentia::audience {

// 標本の投稿を、書いた人ごとに数えたもの。だれが書いたかは残らない
struct SampleAuthors {
    std::int64_t posts = 0;
    std::int64_t authors = 0;
    std::int64_t same_author_pairs = 0; // 同じ人の投稿の組の数。3 件書いた人は 3 組
};
inline constexpr std::int64_t kMinSamplePosts = 30;

// 声を出した人。標本が 30 件に足りなければ失敗
//   多いほうは、標本の中の「投稿 1 件あたりの人数」を全体に当てたもの。標本が小さいと、
//   同じ人の投稿がそろわないので、本当より多く出る
//   少ないほうは、2 件を選んで同じ人に当たる割合から逆に数えたもの。よく書く人に偏るほど、
//   本当より少なく出る
[[nodiscard]] support::Expected<Range> people_speaking(std::int64_t post_count,
                                                       const SampleAuthors& sample);

// 見た人のうち、声を出す人の割合。出どころごと
struct SpeakingRate {
    double low = 0;
    double high = 0;
    std::string source;
};
// 目にした人。割合の出どころが 1 つも無ければ失敗
[[nodiscard]] support::Expected<Range> people_seeing(const Range& speaking,
                                                     std::span<const SpeakingRate> rates);

enum class Confidence : std::uint8_t { Low, Middle, High };
// 独立した出どころが 2 つ以上で、上限が下限の 3 倍以内なら高い。10 倍以内なら中くらい
[[nodiscard]] Confidence confidence_of(const Range& range, int source_count);
[[nodiscard]] std::string_view confidence_label(Confidence confidence);

} // namespace tendentia::audience
