// Domain: trend-analysis
#include "analysis/trend_day.h"

namespace tendentia::analysis {
namespace {

// 日本時間の 7 時は、協定世界時の前の日の 22 時
constexpr std::chrono::hours kStartInUtc{-2};

} // namespace

TrendDay trend_day_of(support::UtcTime time) {
    return std::chrono::floor<std::chrono::days>(time - kStartInUtc);
}

support::UtcTime start_of(TrendDay day) { return support::UtcTime(day) + kStartInUtc; }

std::string day_text(TrendDay day) { return support::iso_date(day); }

std::optional<TrendDay> day_from_text(std::string_view text) {
    const auto time = support::time_from_iso(std::string(text) + "T00:00:00.000Z");
    if (!time) return std::nullopt;
    return std::chrono::floor<std::chrono::days>(*time);
}

} // namespace tendentia::analysis
