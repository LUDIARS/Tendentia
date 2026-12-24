// Domain: trend-crawler
#pragma once
// 話題を比べるためのキー
#include <string>
#include <string_view>

namespace tendentia::trend {

// 全角と半角、大文字と小文字、空白と記号の違いを畳む。DB の item_key に入るので、Node 版の
// trendKey と同じ値にする。違うのは 2 つだけ: 語の終わりの Σ は σ になる (Node 版は ς)。
// 長さの上限が 4 バイトの文字の途中に当たると、その文字を落とす (Node 版は半分を残す)
[[nodiscard]] std::string trend_key(std::string_view title);

} // namespace tendentia::trend
