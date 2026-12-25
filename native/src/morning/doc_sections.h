// Domain: trend-analysis
#pragma once
// 集計を、Claude Docs「推移と予測」の各節の Markdown と、グラフのコードに変える。
// 数字は集計からそのまま写し、文はここに書いてある決まった形だけを使う
#include "morning/report_summary.h"

#include <portus/json.hpp>

#include <string>

namespace tendentia::morning {

[[nodiscard]] portus::Json doc_sections(const ReportSummary& summary);

struct GridWidget {
    std::string code; // Claude Docs のグラフ (1 行)
    std::string caption;
};
// 分野 × 日 のマス目。新しい 28 日分まで
[[nodiscard]] GridWidget grid_widget(const ReportSummary& summary);

} // namespace tendentia::morning
