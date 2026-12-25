// Domain: trend-crawler
#pragma once
// ツリーマップの割り付け。重みに比例した広さの四角で、枠を隙間なく埋める
//   squarified (Bruls ほか) で、なるべく正方形に近い形を選ぶ
#include <cstddef>
#include <span>
#include <vector>

namespace tendentia::screens {

struct Rect {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};

struct Cell {
    std::size_t index = 0; // weights の中の位置
    Rect rect;
};

struct MinSize {
    double width = 0;
    double height = 0;
};

// 重い順に置く。0 以下と、数でない重みは置かない
[[nodiscard]] std::vector<Cell> squarify(std::span<const double> weights, const Rect& frame);

// 先頭から count 個を置き、どれかが min より細くなるなら 1 つ減らしてやり直す。少なくとも 1
// つは置く
//   重みの差が大きいと細長い四角ができ、字が 1 つずつ縦に並んでしまうため
[[nodiscard]] std::vector<Cell> squarify_readable(std::span<const double> weights,
                                                  const Rect& frame, std::size_t count,
                                                  const MinSize& min);

} // namespace tendentia::screens
