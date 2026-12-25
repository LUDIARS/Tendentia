// Domain: trend-analysis
#pragma once
// Grok と Claude に頼む仕事の入切と、1 日の上限。はじめは全部「切」
#include "grok/grok_job.h"
#include "support/expected.h"

#include <portus/json.hpp>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace tendentia::research {

inline constexpr std::size_t kJobCount = 8;
[[nodiscard]] std::span<const grok::Job> all_jobs(); // T-1 から順
[[nodiscard]] std::string_view job_label(grok::Job job);
[[nodiscard]] std::optional<grok::Job> job_from_id(std::string_view id); // "T-6"
[[nodiscard]] bool is_scheduled(grok::Job job); // T-1〜T-5。残りは話題ごとに都度

struct JobSetting {
    bool is_enabled = false;
    int daily_cap = 1; // 都度の仕事だけ。定期の仕事は 1 回ずつ

    bool operator==(const JobSetting&) const = default;
};

struct ResearchSettings {
    std::array<JobSetting, kJobCount> jobs;
    bool is_writer_enabled = false; // Claude に理由と背景の文を書いてもらう
    int writer_daily_cap = 10;

    [[nodiscard]] const JobSetting& of(grok::Job job) const;
    [[nodiscard]] bool has_enabled_job() const;
    bool operator==(const ResearchSettings&) const = default;
};

[[nodiscard]] ResearchSettings default_settings();
// 直すところがあれば、日本語で返す
[[nodiscard]] support::Expected<ResearchSettings> read_settings(const portus::Json& written);
[[nodiscard]] portus::Json to_json(const ResearchSettings& settings);

} // namespace tendentia::research
