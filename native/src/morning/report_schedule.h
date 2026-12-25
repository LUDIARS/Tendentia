// Domain: trend-analysis
#pragma once
// 報告の本文に書かれた「これから先の日付」を、予定として取り出す
#include "morning/continuity.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

enum class Precision : std::uint8_t { Day, Month };

struct ScheduledEvent {
    std::string date; // Day なら "2026-12-19"、Month なら "2027-03"
    Precision precision = Precision::Day;
    std::string text; // 本文の、その日付が出てくる文
    std::string genre;
    std::string reported_on;
    std::string entry_key;
};
// 1 つの話題の中で同じ日付が何度も出るときは、最初の 1 文だけ
[[nodiscard]] std::vector<ScheduledEvent> scheduled_events(const TopicEntry& entry);

struct CheckedEvent {
    ScheduledEvent event;
    bool has_reappeared = false; // その日か翌日の報告に、同じ話題がもう一度出た
};
// 日付の過ぎた予定だけを確かめる
[[nodiscard]] std::vector<CheckedEvent> check_past_events(
    std::span<const ScheduledEvent> events, std::span<const std::string> report_dates,
    const std::function<bool(std::string_view entry_key, std::string_view date)>& reappears_on);

} // namespace tendentia::morning
