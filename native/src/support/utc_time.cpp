// Domain: native-foundation
#include "support/utc_time.h"

#include <portus/text.hpp>
#include <portus/util.hpp>

#include <format>

namespace tendentia::support {

UtcTime current_time() {
    return std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
}

std::string iso_text(UtcTime time) { return portus::iso_time(time.time_since_epoch().count()); }

std::optional<UtcTime> time_from_iso(std::string_view text) {
    const std::optional<std::int64_t> milliseconds = portus::parse_iso8601_ms(text);
    if (!milliseconds) return std::nullopt;
    return UtcTime(std::chrono::milliseconds(*milliseconds));
}

std::string japan_time_text(UtcTime time) {
    constexpr std::chrono::hours kJapanOffset{9};
    const UtcTime local = time + kJapanOffset;
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date(day);
    const std::chrono::hh_mm_ss clock(local - day);
    return std::format("{}/{} {:02}:{:02}", static_cast<unsigned>(date.month()),
                       static_cast<unsigned>(date.day()), clock.hours().count(),
                       clock.minutes().count());
}

std::string iso_date(std::chrono::sys_days day) {
    constexpr std::size_t kDateLength = 10;
    return iso_text(day).substr(0, kDateLength);
}

} // namespace tendentia::support
