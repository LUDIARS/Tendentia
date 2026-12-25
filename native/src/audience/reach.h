// Domain: trend-analysis
#pragma once
// 刺さりうる人。その分野の趣味があって X も使っている人を、公的な統計だけで数える
#include "audience/public_stats.h"
#include "audience/range.h"

namespace tendentia::audience {

struct Reach {
    Hobby hobby = Hobby::Game;
    Range people;
    ByAge<Range> by_age; // 人
};

// 分野に当たる趣味が調査に無ければ nullptr。計算は初めの 1 回だけ
//   年代が同じなら、X を使う人も使わない人も、趣味のある割合は同じとみなす
[[nodiscard]] const Reach* reach_of(trend::Genre genre);

} // namespace tendentia::audience
