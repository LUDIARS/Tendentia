// Domain: trend-crawler
#pragma once
// 「あなたの傾向」。ログインした本人が直近 90 日に開いた記録から、割合と回数と話題を見せる
#include "trend_store/tendency.h"

#include <portus/markup.hpp>

namespace tendentia::screens {

[[nodiscard]] portus::markup::Html tendency_screen(const trend_store::Tendency& tendency);

} // namespace tendentia::screens
