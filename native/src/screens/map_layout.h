// Domain: trend-crawler
#pragma once
// マップの大きさの決め方。ジャンルのブロックの中に、注目の話題を興味の度合いに合わせた広さで並べる
//   話題の広さは、ジャンルに関係なく興味だけで決める。同じ興味なら、どのブロックでもほぼ同じ大きさになる
#include "screens/treemap.h"
#include "trend/trend_map.h"
#include "trend/types.h"

#include <cstddef>
#include <span>
#include <vector>

namespace tendentia::screens {

struct PlacedWord {
    std::size_t tile = 0; // tiles の中の位置
    Rect rect;            // ブロックの左上から
};

struct PlacedBlock {
    trend::Genre genre = trend::Genre::General;
    Rect rect;
    std::vector<PlacedWord> words;
    std::size_t hidden_count = 0; // 入りきらなかった話題の数
};

struct MapLayout {
    double height = 0;
    std::vector<PlacedBlock> blocks;
};

// genres (画面の順) の話題を、幅 width の枠に敷き詰める。話題の無いジャンルは出さない
[[nodiscard]] MapLayout lay_out_map(std::span<const trend::MapTile> tiles,
                                    std::span<const trend::Genre> genres, double width);

// 興味 0 の話題も小さく残す
[[nodiscard]] double tile_weight(double interest);

struct WordLook {
    int font_size = 12;
    int lines = 1;       // 四角に入る行の数
    bool is_hot = false; // 濃い背景に白い字
    int lightness = 0;   // 背景の明るさ (%)
};
[[nodiscard]] WordLook word_look(const Rect& rect, double interest);

} // namespace tendentia::screens
