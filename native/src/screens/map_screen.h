// Domain: trend-crawler
#pragma once
// マップの画面。保存したマップの見出し、ジャンルの選び方、興味の設定、ツリーマップ
#include "screens/map_presets.h"
#include "trend/trend_map.h"

#include <portus/markup.hpp>

namespace tendentia::screens {

struct MapScreenView {
    const trend::TrendMap& map;
    const MapPresets& presets;
    double width = 0;             // 敷き詰める幅 (px)
    bool can_personalize = false; // 興味の設定を出し、開いた記録を送る
    bool is_renaming = false;     // 開いているマップの名前を、入力欄にする
};

[[nodiscard]] portus::markup::Html map_screen(const MapScreenView& view);

} // namespace tendentia::screens
