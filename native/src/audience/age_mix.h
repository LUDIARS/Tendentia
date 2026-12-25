// Domain: trend-analysis
#pragma once
// 話題がどの年代に多いか。プロフィールに自分で年代を書いた人の割合を、ふだんの割合と比べる
//   若い人ほど年代を書くので、割合をそのまま使うと若く出る。ふだんの標本で割って、この癖を消す
//   扱うのは集めた件数だけ。1 人ずつの年代は、ここまで来ない
#include "audience/public_stats.h"
#include "audience/range.h"
#include "support/expected.h"

#include <cstdint>
#include <optional>

namespace tendentia::audience {

using AgeCounts = ByAge<std::int64_t>;

struct AgeMix {
    ByAge<Range> share; // X を使う人の中での構成。value は足すと 1
    ByAge<Range> lift;  // ふだんの何倍か
    std::int64_t declared = 0;
};

inline constexpr std::int64_t kMinDeclared = 30;
// topic と usual は、標本のうち年代を書いた人の数。どちらかが 30 人に足りなければ失敗
[[nodiscard]] support::Expected<AgeMix> age_mix(const AgeCounts& topic, const AgeCounts& usual);

// 話題ごとの差が分からないときに見せる、X を使う人全体の構成。計算は初めの 1 回だけ
[[nodiscard]] const ByAge<Range>& usual_mix();

struct GroupCount {
    std::int64_t members = 0;
    std::int64_t profiles = 0; // 標本の人数。書いていない人も入れる
};
inline constexpr std::int64_t kMinMembers = 10;
// グループ (学生など) がふだんの何倍いるか。どちらかが 10 人に足りなければ無い
[[nodiscard]] std::optional<Range> group_lift(const GroupCount& topic, const GroupCount& usual);

} // namespace tendentia::audience
