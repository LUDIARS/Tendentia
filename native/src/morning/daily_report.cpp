// Domain: trend-analysis
#include "morning/daily_report.h"

#include "morning/report_text.h"
#include "support/utc_time.h"

#include <portus/web/text/nfkc.hpp>
#include <portus/web/text/text.hpp>
#include <portus/web/text/utf8.hpp>

#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <system_error>
#include <utility>

namespace tendentia::morning {
namespace {

namespace js = portus::web::js;

constexpr std::string_view kTopic = "- 話題: ";
constexpr std::string_view kAttention = "- 何が注目されたか: ";
constexpr std::string_view kMissing = "- 未取得: ";
constexpr std::string_view kWindow = "- 調べた時間の範囲: ";
constexpr std::string_view kVoices = "- ゲームの声の件数: ";
constexpr std::string_view kTopicCount = "- 話題の件数: ";
constexpr std::string_view kMethod = "調査方法:";
constexpr std::size_t kDateBytes = 10;

// text が pattern の形で始まるか。pattern の 0 は数字 1 つ、ほかはその文字
bool starts_like(std::string_view text, std::string_view pattern) {
    if (text.size() < pattern.size()) return false;
    for (std::size_t at = 0; at < pattern.size(); ++at) {
        const bool matches = pattern[at] == '0' ? is_digit(static_cast<unsigned char>(text[at]))
                                                : text[at] == pattern[at];
        if (!matches) return false;
    }
    return true;
}

// "<数字><after>" で始まれば、その数
std::optional<std::int64_t> leading_number(std::string_view text, std::string_view after) {
    std::int64_t number = 0;
    const char* const end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, number);
    if (error != std::errc{} || !is_digit(static_cast<unsigned char>(text.front())))
        return std::nullopt;
    const std::string_view rest = text.substr(static_cast<std::size_t>(stopped - text.data()));
    return rest.starts_with(after) ? std::optional(number) : std::nullopt;
}

std::optional<std::int64_t> count_in(std::string_view line, std::string_view label) {
    if (!line.starts_with(label)) return std::nullopt;
    return leading_number(line.substr(label.size()), "件");
}

// "# … 2026-12-16"
std::optional<std::string> heading_date(std::string_view line) {
    if (!line.starts_with("# ")) return std::nullopt;
    const std::string trimmed = js_trim(line);
    if (trimmed.size() < kDateBytes + 2) return std::nullopt;
    const std::string_view date = std::string_view(trimmed).substr(trimmed.size() - kDateBytes);
    return starts_like(date, "0000-00-00") ? std::optional(std::string(date)) : std::nullopt;
}

// "## 3. ニュース・社会"
std::optional<ReportEntry> section_of(std::string_view line) {
    constexpr std::string_view kMark = "## ";
    constexpr std::string_view kDot = ". ";
    if (!line.starts_with(kMark)) return std::nullopt;
    const std::string_view rest = line.substr(kMark.size());
    const std::optional<std::int64_t> number = leading_number(rest, kDot);
    if (!number) return std::nullopt;
    const std::string_view genre = rest.substr(rest.find(kDot) + kDot.size());
    if (genre.empty()) return std::nullopt;
    ReportEntry entry;
    entry.number = *number;
    entry.genre = normalized_genre(genre);
    return entry;
}

bool is_window(std::string_view line) {
    constexpr std::string_view kTime = "0000-00-00 00:00";
    constexpr std::string_view kTo = " 〜 ";
    if (!line.starts_with(kWindow)) return false;
    const std::string_view from = line.substr(kWindow.size());
    if (!starts_like(from, kTime)) return false;
    const std::string_view rest = from.substr(kTime.size());
    return rest.starts_with(kTo) && starts_like(rest.substr(kTo.size()), kTime);
}

std::vector<std::string> urls_in(std::string_view text) {
    std::vector<std::string> urls;
    for (std::size_t at = 0; at < text.size();) {
        const std::string_view rest = text.substr(at);
        const std::size_t scheme = rest.starts_with("https://")  ? 8
                                   : rest.starts_with("http://") ? 7
                                                                 : 0;
        std::size_t end = scheme;
        while (scheme != 0 && end < rest.size() && js::whitespace_at(rest, end) == 0 &&
               rest[end] != ')' && !rest.substr(end).starts_with("）"))
            ++end;
        if (end > scheme) urls.emplace_back(rest.substr(0, end));
        at += end > scheme ? end : 1;
    }
    return urls;
}

// "- 根拠: …"、"- 参考（同じ日の別の記事）: …"
std::optional<EvidenceLine> evidence_of(std::string_view line) {
    constexpr std::array<std::pair<std::string_view, bool>, 2> kRoles{
        {{"- 根拠", true}, {"- 参考", false}}};
    constexpr std::string_view kNoteStart = "（";
    constexpr std::string_view kNoteEnd = "）";
    for (const auto& [label, is_evidence] : kRoles) {
        if (!line.starts_with(label)) continue;
        std::string_view rest = line.substr(label.size());
        if (rest.starts_with(kNoteStart)) {
            const std::size_t end = rest.find(kNoteEnd);
            if (end == std::string_view::npos) return std::nullopt;
            rest = rest.substr(end + kNoteEnd.size());
        }
        if (!rest.starts_with(": ") || rest.size() == 2) return std::nullopt;
        return EvidenceLine{.is_evidence = is_evidence, .urls = urls_in(rest)};
    }
    return std::nullopt;
}

bool read_preface(std::string_view line, DailyReport& report) {
    if (is_window(line) || count_in(line, kTopicCount) || line.starts_with("- 日付:") ||
        line.starts_with("- 未取得の分野:"))
        return true;
    if (const auto voices = count_in(line, kVoices)) {
        report.voice_count = voices;
        return true;
    }
    if (!line.starts_with(kMethod)) return false;
    report.method = js_trim(line.substr(kMethod.size()));
    return true;
}

bool read_entry_line(std::string_view line, ReportEntry& entry) {
    const auto take = [line](std::string_view label, std::optional<std::string>& out) {
        if (!line.starts_with(label)) return false;
        out = js_trim(line.substr(label.size()));
        return true;
    };
    if (take(kTopic, entry.topic) || take(kAttention, entry.attention) ||
        take(kMissing, entry.missing_reason))
        return true;
    std::optional<EvidenceLine> evidence = evidence_of(line);
    if (evidence) entry.sources.push_back(*std::move(evidence));
    return evidence.has_value();
}

// 読めない行なら、その理由
std::optional<std::string> read_line(std::string_view line, DailyReport& report) {
    if (js_trim(line).empty()) return std::nullopt;
    if (std::optional<std::string> date = heading_date(line)) {
        report.date = *std::move(date);
        return std::nullopt;
    }
    if (std::optional<ReportEntry> entry = section_of(line)) {
        report.entries.push_back(*std::move(entry));
        return std::nullopt;
    }
    const bool is_preface = report.entries.empty();
    if (is_preface ? read_preface(line, report) : read_entry_line(line, report.entries.back()))
        return std::nullopt;
    constexpr std::size_t kQuotedUnits = 40;
    return (is_preface ? "前書きに読めない行: " : "分野の中に読めない行: ") +
           js::slice_units(line, kQuotedUnits);
}

std::optional<std::string> problem_of(const DailyReport& report) {
    if (report.date.empty()) return "日付入りの見出しが無い";
    if (!is_date(report.date)) return "見出しの日付が暦に無い";
    if (report.entries.empty()) return "分野が 1 つも無い";
    for (const ReportEntry& entry : report.entries) {
        if (entry.topic.has_value() == entry.missing_reason.has_value())
            return "分野 " + std::to_string(entry.number) + " は話題か未取得のどちらか一方が要る";
    }
    return std::nullopt;
}

std::chrono::sys_days sys_day(std::int64_t number) {
    return std::chrono::sys_days(std::chrono::days(number));
}

} // namespace

support::Expected<DailyReport> parse_report(std::string_view text, std::string_view file_name) {
    constexpr std::string_view kBom = "\xEF\xBB\xBF";
    if (text.starts_with(kBom)) text.remove_prefix(kBom.size());
    const auto at_line = [file_name](std::size_t number, const std::string& problem) {
        return support::failure(std::string(file_name) + ":" + std::to_string(number) + ": " +
                                problem);
    };
    DailyReport report;
    std::size_t number = 0;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        ++number;
        if (const auto problem = read_line(line, report)) return at_line(number, *problem);
    }
    if (const auto problem = problem_of(report)) return at_line(1, *problem);
    return report;
}

std::string normalized_genre(std::string_view raw) {
    const std::u32string letters = code_points(js::nfkc(raw));
    const std::size_t open = letters.find(U'(');
    if (open == std::u32string::npos) return js_trim(utf8(letters));
    std::size_t name_end = open;
    while (name_end > 0 && is_js_space(letters[name_end - 1])) --name_end;
    const std::u32string_view all(letters);
    return js_trim(utf8(all.substr(0, name_end)) + " " + utf8(all.substr(open)));
}

bool is_date(std::string_view text) {
    if (text.size() != kDateBytes || !starts_like(text, "0000-00-00")) return false;
    const std::optional<support::UtcTime> time =
        support::time_from_iso(std::string(text) + "T00:00:00.000Z");
    return time && support::iso_text(*time).starts_with(text);
}

DateParts date_parts(std::string_view date) {
    constexpr std::size_t kMonthAt = 5;
    constexpr std::size_t kDayAt = 8;
    const auto number_at = [date](std::size_t at) {
        if (at >= date.size()) return 0;
        const std::string_view rest = date.substr(at);
        return static_cast<int>(leading_number(rest.substr(0, rest.find('-')), "").value_or(0));
    };
    return {.year = number_at(0), .month = number_at(kMonthAt), .day = number_at(kDayAt)};
}

std::int64_t day_number(std::string_view date) {
    const std::optional<support::UtcTime> time =
        support::time_from_iso(std::string(date) + "T00:00:00.000Z");
    if (!time) return 0;
    return std::chrono::floor<std::chrono::days>(*time).time_since_epoch().count();
}

std::string date_after(std::string_view date, std::int64_t days) {
    return support::iso_date(sys_day(day_number(date) + days));
}

} // namespace tendentia::morning
