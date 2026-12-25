// Domain: trend-analysis
#pragma once
// 次に頼む仕事を 1 つ決める。時計と記録だけから決まり、起動し直しても同じ仕事と同じ入力になる
#include "analysis/outlook.h"
#include "research/page_proof.h"
#include "research/research_store.h"
#include "support/utc_time.h"

#include <optional>
#include <span>
#include <string>

namespace tendentia::research {

struct PlannedJob {
    grok::JobRequest request;
    std::string record_subject; // 記録に残す対象。話題のキーか、受け持つ日
    std::string topic;          // 都度の仕事の話題の題名。定期なら空
    TimeWindow window;          // 調べる期間
};

struct PlanView {
    const ResearchSettings& settings;
    std::span<const RunRecord> runs; // 直近 40 日分。古い順
    const analysis::Outlook* outlook = nullptr;
    std::span<const Miss> misses;
    std::span<const std::string> sampled; // 今日 X の標本を取った話題のキー
    support::UtcTime now{};
};
inline constexpr std::chrono::days kPlanMemory{40};

[[nodiscard]] analysis::TrendDay japan_date(support::UtcTime time);
[[nodiscard]] std::string japan_iso_text(support::UtcTime time); // "2026-12-25T07:00:00+09:00"

// その日に続けて 3 回失敗したか。Grok と Claude で別々に数える
[[nodiscard]] bool is_stopped_today(std::span<const RunRecord> runs, bool is_writer,
                                    analysis::TrendDay today);
// 頼むものが無ければ nullopt
[[nodiscard]] std::optional<PlannedJob> next_job(const PlanView& input);
// 次に文を書いてもらう話題。Grok の調べを待っている話題は後にする
[[nodiscard]] const analysis::TopicOutlook* next_topic_to_write(const PlanView& input);

} // namespace tendentia::research
