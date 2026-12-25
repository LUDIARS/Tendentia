// Domain: trend-analysis
#pragma once
// 朝の報告 (YYYY-MM-DD.md「Tendentia — 24分野の話題」) を読む。
// 形の違う行は、捨てずに失敗させる (黙って欠けた集計を出さないため)
#include "support/expected.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

struct EvidenceLine {
    bool is_evidence = false; // 根拠。false なら参考
    std::vector<std::string> urls;
};

struct ReportEntry {
    std::int64_t number = 0;
    std::string genre;
    std::optional<std::string> topic;
    std::optional<std::string> attention;      // 何が注目されたか
    std::optional<std::string> missing_reason; // topic が無いときだけ
    std::vector<EvidenceLine> sources;
};

struct DailyReport {
    std::string date; // "2026-12-16"
    std::optional<std::int64_t> voice_count;
    std::string method; // 調査方法。無ければ空
    std::vector<ReportEntry> entries;
};

// file_name は、失敗を伝える文に使う
[[nodiscard]] support::Expected<DailyReport> parse_report(std::string_view text,
                                                          std::string_view file_name);
// 見出しの全角と半角の揺れ (「若者（Z世代）」と「若者 (Z世代)」) を 1 つの名前に寄せる
[[nodiscard]] std::string normalized_genre(std::string_view raw);
// "2026-12-16" の形で、暦にある日付か
[[nodiscard]] bool is_date(std::string_view text);
struct DateParts {
    int year = 0;
    int month = 0;
    int day = 0; // "2027-03" のように月だけなら 0
};
[[nodiscard]] DateParts date_parts(std::string_view date);
// 1970-01-01 からの日数。is_date が true のものだけを渡す
[[nodiscard]] std::int64_t day_number(std::string_view date);
[[nodiscard]] std::string date_after(std::string_view date, std::int64_t days);

} // namespace tendentia::morning
