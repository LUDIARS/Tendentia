// Domain: trend-crawler
#pragma once
// 「見通し」。話題がまだ残っている確率と値の動きを、幅、件数、これまでの当たり方と一緒に出す
//   出せないものは、0 や平均で埋めずに、足りないものを書く
#include "analysis/outlook.h"
#include "research/research_worker.h"

#include <portus/markup.hpp>

#include <map>
#include <string>

namespace tendentia::screens {

struct OutlookView {
    const analysis::Outlook* outlook = nullptr;        // まだ 1 日も記録が無ければ nullptr
    const research::ResearchState* research = nullptr; // 調べものを動かしていなければ nullptr
    std::map<std::string, std::string> source_names;   // 取得元の id → 名前
};
// 仕事の入切と、最近の結果
[[nodiscard]] portus::markup::Html research_form(const research::ResearchState& state);
[[nodiscard]] portus::markup::Html outlook_screen(const OutlookView& view);

} // namespace tendentia::screens
