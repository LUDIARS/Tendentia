// Domain: trend-analysis
#pragma once
// 幅を出すための引き直し。種が同じなら、どのコンパイラでも同じ値になる
//   標準の分布は実装ごとに値が違うので、使わない
#include "audience/range.h"

#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

namespace tendentia::audience {

inline constexpr std::size_t kDrawCount = 2'000;
inline constexpr std::uint32_t kDrawSeed = 20261225;

class Draws {
public:
    explicit Draws(std::uint32_t seed = kDrawSeed) : random_(seed) {}

    [[nodiscard]] double uniform(); // 0 より大きく 1 より小さい
    [[nodiscard]] double normal();  // 平均 0、分散 1
    [[nodiscard]] double gamma(double shape);
    // 件数から、割合の組を 1 つ引く。counts と同じ長さで、足すと 1
    [[nodiscard]] std::vector<double> shares(std::span<const double> counts);

private:
    std::mt19937 random_;
};

// drawn の 5〜95%。value は幅の中に収める。drawn は空でないこと
[[nodiscard]] Range range_of(double value, std::vector<double> drawn);

} // namespace tendentia::audience
