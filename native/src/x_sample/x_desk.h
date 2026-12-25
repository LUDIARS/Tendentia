// Domain: trend-analysis
#pragma once
// X から取るものを 1 つずつ進める。順番は、ふだんの標本、選んだ話題の件数と標本、ほかの話題の件数
//   取りに行く前に、その回のいちばん高い額を足して月の上限を超えるなら、取らない
#include "analysis/outlook.h"
#include "x_sample/post_source.h"
#include "x_sample/x_store.h"

#include <optional>
#include <span>
#include <string>

namespace tendentia::x_sample {

struct Step {
    RequestKind kind = RequestKind::Count;
    std::string topic_key; // ふだんの標本なら空
    std::string query;
    TimeSpan span;
    int size = 0; // 標本の件数

    [[nodiscard]] MicroDollars highest_cost() const;
};

// 年代を答えられるまで続けて見る日数。1 日の標本だけでは、年代を書いた人が足りないことが多い
inline constexpr std::chrono::days kFollowDays{3};
inline constexpr std::chrono::days kRequestMemory{8}; // 次を決めるのに使う記録
inline constexpr std::chrono::days kUsualMemory{56};  // ふだんの標本を足し合わせる日数

struct StepInputsView {
    const XSettings& settings;
    const analysis::Outlook* outlook = nullptr;
    std::span<const RequestRecord> requests;      // kRequestMemory の分。古い順
    const std::map<std::string, Tally>& followed; // 前の kFollowDays 日の、話題ごとの標本
    support::UtcTime now{};
};
// 取るものが無ければ nullopt
[[nodiscard]] std::optional<Step> next_step(const StepInputsView& input);
// その日に続けて 3 回失敗したか
[[nodiscard]] bool is_stopped_on(std::span<const RequestRecord> requests, analysis::TrendDay day);

[[nodiscard]] bool fits_cap(const XSettings& settings, MicroDollars spent, MicroDollars cost);

enum class Progress : std::uint8_t { Idle, Worked, Failed };
[[nodiscard]] Progress work_once(lapilli::sqlite::Database& analysis,
                                 const analysis::Outlook* outlook, PostSource& source,
                                 support::UtcTime now);

} // namespace tendentia::x_sample
