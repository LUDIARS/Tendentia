// Domain: trend-analysis
#pragma once
// X を使っている人の数。人口と利用率を掛けた推定
#include "audience/draws.h"
#include "audience/public_stats.h"

namespace tendentia::audience {

[[nodiscard]] ByAge<double> x_users();
[[nodiscard]] ByAge<double> x_users(Draws& draws); // 利用率を、調査の誤差の分だけ揺らす

} // namespace tendentia::audience
