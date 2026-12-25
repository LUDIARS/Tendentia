// Domain: trend-analysis
#pragma once
// 1 日に 1 回の解析。まだ記録していない日を古い順に 1 日ずつ進める
//   1. その日の話題を記録する  2. 1・3・7 日前の話題がまだあるかを確かめる  3.
//   その日までの記録だけで予測する 初めて動かした日は、残っている巡回の記録を古い日から順にたどる
//   (答え合わせがすぐに見られる)
#include "analysis/analysis_store.h"
#include "support/utc_time.h"

#include <lapilli/sqlite.hpp>

#include <functional>

namespace tendentia::analysis {

// 記録した日数を返す。1 日ごとに書き終えるので、途中で止めても続きから始まる
int run_due_days(lapilli::sqlite::Database& trends, lapilli::sqlite::Database& analysis,
                 support::UtcTime now, const std::function<bool()>& should_stop);

} // namespace tendentia::analysis
