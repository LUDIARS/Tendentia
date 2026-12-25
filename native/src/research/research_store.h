// Domain: trend-analysis
#pragma once
// Grok と Claude に頼んだ記録 (analysis.db)。答えは、検査を通った行だけを URL を除いて残す
#include "analysis/trend_day.h"
#include "research/context_note.h"
#include "research/research_settings.h"
#include "support/utc_time.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::research {

inline constexpr std::string_view kWriterJob = "writer"; // Claude の文。Grok の仕事は "T-1"〜

void ensure_research_tables(lapilli::sqlite::Database& analysis);

[[nodiscard]] ResearchSettings load_settings(lapilli::sqlite::Database& analysis);
void save_settings(lapilli::sqlite::Database& analysis, const ResearchSettings& settings);

struct RunRecord {
    std::string job;                  // "T-6" か kWriterJob
    std::string subject;              // 話題のキー。定期の仕事では、受け持つ日 ("2026-12-25")
    analysis::TrendDay finished_on{}; // 日本の日付
    bool is_ok = false;
    std::string reason; // 失敗の理由
    std::int64_t kept = 0;
    std::int64_t dropped = 0;
};
void record_run(lapilli::sqlite::Database& analysis, const RunRecord& run,
                std::span<const portus::Json> rows);
// 古い順
[[nodiscard]] std::vector<RunRecord> runs_since(lapilli::sqlite::Database& analysis,
                                                analysis::TrendDay day);

// 確かめた行を、話題の証拠の続きに足す
void add_grok_evidence(lapilli::sqlite::Database& analysis, analysis::TrendDay day,
                       std::string_view topic_key, std::span<const portus::Json> rows);
[[nodiscard]] std::vector<NumberedEvidence> evidence_for(lapilli::sqlite::Database& analysis,
                                                         analysis::TrendDay day,
                                                         std::string_view topic_key);

void record_notes(lapilli::sqlite::Database& analysis, analysis::TrendDay day,
                  std::string_view topic_key, std::span<const ContextNote> notes);
[[nodiscard]] std::map<std::string, std::vector<ContextNote>> notes_on(
    lapilli::sqlite::Database& analysis, analysis::TrendDay day);

// T-7 で見つけ、ページで値を確かめた公開の資料。話題のキーごとの、画面に出す文
[[nodiscard]] std::map<std::string, std::vector<std::string>> population_sources(
    lapilli::sqlite::Database& analysis, analysis::TrendDay from);

struct Miss {
    std::string topic_key;
    std::string title;
    int horizon_days = 0;
    double probability = 0; // 残ると言った確率
    bool is_listed = false; // 本当に残っていたか
};
// その日に答えの出た予測のうち、強く言って外れたもの。外れの大きい順
[[nodiscard]] std::vector<Miss> misses_on(lapilli::sqlite::Database& analysis,
                                          analysis::TrendDay day);

void prune_research_before(lapilli::sqlite::Database& analysis, analysis::TrendDay day);

} // namespace tendentia::research
