// Domain: trend-analysis
#pragma once
// X から取った件数と、使った額の台帳 (analysis.db)。個人のことは 1 つも入らない
#include "analysis/trend_day.h"
#include "x_sample/tally.h"
#include "x_sample/x_settings.h"

#include <lapilli/sqlite.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::x_sample {

void ensure_x_tables(lapilli::sqlite::Database& analysis);

[[nodiscard]] XSettings load_x_settings(lapilli::sqlite::Database& analysis);
void save_x_settings(lapilli::sqlite::Database& analysis, const XSettings& settings);

enum class RequestKind : std::uint8_t { Count, TopicSample, UsualSample };

struct RequestRecord {
    RequestKind kind = RequestKind::Count;
    std::string subject; // 話題のキー。ふだんの標本なら空
    analysis::TrendDay day{};
    std::optional<bool> is_ok; // 答えを待っているか、待つ間に止まったなら無い
    std::string reason;
};

// 取りに行く前に、いちばん高い額で書いておく。途中で止まっても、使った額を少なく数えない
[[nodiscard]] std::int64_t record_request(lapilli::sqlite::Database& analysis,
                                          const RequestRecord& request, support::UtcTime now,
                                          MicroDollars highest_cost);
void settle_request(lapilli::sqlite::Database& analysis, std::int64_t id, MicroDollars cost);
// 失敗しても課金されていないとは限らないので、額は変えない
void fail_request(lapilli::sqlite::Database& analysis, std::int64_t id, std::string_view reason);
[[nodiscard]] std::vector<RequestRecord> requests_since(lapilli::sqlite::Database& analysis,
                                                        analysis::TrendDay day); // 古い順
// 月は UTC の暦の月。X の請求の区切りも UTC
[[nodiscard]] MicroDollars spent_in_month(lapilli::sqlite::Database& analysis,
                                          support::UtcTime now);

void record_counts(lapilli::sqlite::Database& analysis, analysis::TrendDay day,
                   std::string_view topic_key, const PostCounts& counts);
[[nodiscard]] std::map<std::string, PostCounts> counts_on(lapilli::sqlite::Database& analysis,
                                                          analysis::TrendDay day);

// topic_key が空なら、ふだんの標本
void add_tally(lapilli::sqlite::Database& analysis, analysis::TrendDay day,
               std::string_view topic_key, const Tally& tally);
// from から until まで (両方の日を含む) を足したもの。キーごと
[[nodiscard]] std::map<std::string, Tally> tallies_between(lapilli::sqlite::Database& analysis,
                                                           analysis::TrendDay from,
                                                           analysis::TrendDay until);

[[nodiscard]] std::vector<std::string> sampled_topics(lapilli::sqlite::Database& analysis,
                                                      analysis::TrendDay day);

void prune_x_before(lapilli::sqlite::Database& analysis, analysis::TrendDay day);

} // namespace tendentia::x_sample
