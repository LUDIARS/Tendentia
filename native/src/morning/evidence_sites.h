// Domain: trend-analysis
#pragma once
// 出典の URL を「X の投稿」と「それ以外の媒体」に分けて数える。X は件数だけを持ち、URL
// とアカウント名は集計の外へ出さない
#include "morning/daily_report.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

struct SourceCount {
    std::int64_t x = 0;
    std::int64_t web = 0;
};
[[nodiscard]] SourceCount count_sources(const DailyReport& report); // 参考は数えない

struct Publication {
    std::string host;
    std::int64_t count = 0;
    std::vector<std::string> genres;
};
// X 以外の媒体を、根拠に使われた回数の多い順に
[[nodiscard]] std::vector<Publication> top_publications(std::span<const DailyReport> reports,
                                                        std::size_t limit);

// X の投稿の URL と、アカウント名 (@…) を取り除く
[[nodiscard]] std::string without_personal(std::string_view text);
[[nodiscard]] bool has_personal(std::string_view text);

} // namespace tendentia::morning
