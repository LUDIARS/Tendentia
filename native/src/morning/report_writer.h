// Domain: trend-analysis
#pragma once
// 巡回の記録から、朝の報告 (24 分野に話題を 1 つずつ) を書く。文は決まった形だけで、LLM
// は使わない。 書いたものは parse_report でそのまま読める
#include "analysis/source_book.h"
#include "support/expected.h"
#include "support/utc_time.h"
#include "trend/types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tendentia::morning {

struct PickedTopic {
    trend::Genre genre = trend::Genre::General;
    std::string topic;
    std::int64_t site_count = 1; // 出ているサイトの数
    std::string source_name;
    std::int64_t rank = 0;
    std::string url;
    support::UtcTime first_seen_at{};
};

// since から後に初めて出た話題を、分野ごとに 1 つまで選ぶ。出ているサイトの多い順、次に順位の順。
// 同じ話題は 1 つの分野にだけ出す。個人が題名を書いた取得元と、アカウント名や X の URL
// のあるものは選ばない
[[nodiscard]] std::vector<PickedTopic> pick_topics(const trend::Overview& overview,
                                                   const analysis::SourceBook& sources,
                                                   support::UtcTime since);

struct WrittenReport {
    std::string date; // "2026-12-16"
    std::string text;
};
// 最後の巡回の日の報告。前の日の 7 時から、最後の巡回までに出た話題を載せる。
// 巡回が 1 日より前に止まっていれば失敗
[[nodiscard]] support::Expected<WrittenReport> write_report(const trend::Overview& overview,
                                                            const analysis::SourceBook& sources,
                                                            support::UtcTime now);

} // namespace tendentia::morning
