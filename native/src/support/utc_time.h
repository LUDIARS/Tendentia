// Domain: native-foundation
#pragma once
// 時刻と、DB や応答に書く文字列 (JavaScript の toISOString と同じ形) の行き来
#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace tendentia::support {

using UtcTime = std::chrono::sys_time<std::chrono::milliseconds>;

[[nodiscard]] UtcTime current_time();
[[nodiscard]] std::string iso_text(UtcTime time); // "2026-10-14T09:00:00.000Z"
[[nodiscard]] std::optional<UtcTime> time_from_iso(std::string_view text); // 読めなければ nullopt
[[nodiscard]] std::string japan_time_text(UtcTime time);       // "10/14 18:00" (日本時間)
[[nodiscard]] std::string iso_date(std::chrono::sys_days day); // "2026-10-14"

} // namespace tendentia::support
