// Domain: trend-analysis
#pragma once
// 話題ごとの、きっかけの手がかりの記録 (analysis.db)。見出しと媒体名だけで、URL は残さない
#include "analysis/analysis_store.h"
#include "analysis/cause.h"

#include <lapilli/sqlite.hpp>

#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace tendentia::analysis {

struct TopicCause {
    std::string topic_key;
    Cause cause;
    std::optional<TrendDay> seen_before; // 今の続きより前に、最後に出ていた日
    std::vector<std::string> related;    // 同じ見出しに一緒に出ている話題の題名
};

void record_causes(lapilli::sqlite::Database& analysis, TrendDay day,
                   std::span<const TopicCause> causes);
[[nodiscard]] std::map<std::string, TopicCause> causes_on(lapilli::sqlite::Database& analysis,
                                                          TrendDay day);

// 広がりの大きい話題について、見出しから手がかりを集める
[[nodiscard]] std::vector<TopicCause> find_causes(lapilli::sqlite::Database& analysis,
                                                  std::span<const RecordedTopic> topics,
                                                  std::span<const Mention> mentions,
                                                  support::UtcTime window_start);

} // namespace tendentia::analysis
