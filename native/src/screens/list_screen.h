// Domain: trend-crawler
#pragma once
// リストの画面。ジャンルごとに、注目と、取得元のカードを並べる
#include "trend/types.h"

#include <portus/markup.hpp>

#include <optional>

namespace tendentia::screens {

struct ListScreenView {
    const trend::Overview& overview;
    std::optional<trend::Genre> genre; // 無ければ全部
    bool can_edit = false;             // 取り直しのボタンを出す
};

[[nodiscard]] portus::markup::Html list_screen(const ListScreenView& view);

} // namespace tendentia::screens
