// Domain: trend-analysis
#pragma once
// 解析の 1 日。日本時間の 7 時に始まり、次の日の 7 時に終わる (朝の報告と同じ区切り)
#include "support/utc_time.h"

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace tendentia::analysis {

using TrendDay = std::chrono::sys_days; // 始まりの、日本の日付

[[nodiscard]] TrendDay trend_day_of(support::UtcTime time);
[[nodiscard]] support::UtcTime start_of(TrendDay day);
[[nodiscard]] std::string day_text(TrendDay day); // "2026-12-25"
[[nodiscard]] std::optional<TrendDay> day_from_text(std::string_view text);

} // namespace tendentia::analysis
