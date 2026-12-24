// Domain: trend-crawler
#pragma once
// はじめから入っている取得先。API の鍵なしで公開されている一覧とランキングだけを使う
#include "trend/types.h"

#include <vector>

namespace tendentia::trend {

// 既定に取得先を足した版。増やすときは新しい版を足す (保存済みの設定には、その版の分だけが足される)
struct DefaultSourceRelease {
    int version = 0;
    std::vector<Source> sources;
};

[[nodiscard]] const std::vector<DefaultSourceRelease>& default_source_releases();
[[nodiscard]] int current_defaults_version();

} // namespace tendentia::trend
