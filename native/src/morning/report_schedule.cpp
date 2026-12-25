// Domain: trend-analysis
#include "morning/report_schedule.h"

#include "morning/daily_report.h"
#include "morning/insertion_map.h"
#include "morning/report_text.h"

#include <portus/web/text/nfkc.hpp>
#include <portus/web/text/text.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <set>
#include <utility>

namespace tendentia::morning {
namespace {

namespace js = portus::web::js;

constexpr std::size_t kYearDigits = 4;
constexpr std::size_t kMonthTextBytes = 7; // "2027-03"

// 個人の投稿の反応の数は、予定の説明に要らないので、その文ごと出さない
bool mentions_reaction(std::string_view sentence) {
    constexpr auto kMarks = std::to_array<std::string_view>({"いいね", "リポスト", "@", "＠"});
    return std::ranges::any_of(
        kMarks, [sentence](std::string_view mark) { return sentence.contains(mark); });
}

bool is_bar(char32_t letter) { return letter == U'/' || letter == U'|'; }

// 空白、/ か |、空白。その長さ。無ければ 0
std::size_t separator_at(std::u32string_view text, std::size_t at) {
    std::size_t end = at;
    const auto skip_spaces = [&] {
        const std::size_t begin = end;
        while (end < text.size() && is_js_space(text[end])) ++end;
        return end > begin;
    };
    if (!skip_spaces() || end >= text.size() || !is_bar(text[end])) return 0;
    ++end;
    return skip_spaces() ? end - at : 0;
}

std::string clean_sentence(std::u32string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() && (is_js_space(text[begin]) || is_bar(text[begin]))) ++begin;
    return js_trim(utf8(text.substr(begin)));
}

// 。!? の後ろと、「 / 」「 | 」で切る
std::vector<std::string> sentences_in(std::u32string_view text) {
    std::vector<std::string> sentences;
    const auto add = [&sentences](std::u32string_view part) {
        std::string sentence = clean_sentence(part);
        if (!sentence.empty()) sentences.push_back(std::move(sentence));
    };
    std::size_t begin = 0;
    for (std::size_t at = 1; at < text.size();) {
        constexpr std::u32string_view kEnds = U"。!?";
        const bool is_after_end = at > begin && kEnds.contains(text[at - 1]);
        const std::size_t separator = is_after_end ? 0 : separator_at(text, at);
        if (!is_after_end && separator == 0) {
            ++at;
            continue;
        }
        add(text.substr(begin, at - begin));
        begin = at + separator;
        at = begin + 1;
    }
    add(text.substr(begin));
    return sentences;
}

struct Found {
    std::size_t end = 0; // 見つけた字の、次の位置
    std::optional<int> year;
    int month = 0;
    int day = 0; // 月だけなら 0
};

// 数字 (longest 桁まで) と unit。読めたら位置を進める
std::optional<int> number_with(std::u32string_view text, std::size_t& at, std::size_t shortest,
                               std::size_t longest, char32_t unit) {
    constexpr int kTen = 10;
    int number = 0;
    std::size_t end = at;
    while (end < text.size() && end - at < longest && is_digit(text[end]))
        number = number * kTen + static_cast<int>(text[end++] - U'0');
    if (end - at < shortest || end >= text.size() || text[end] != unit) return std::nullopt;
    at = end + 1;
    return number;
}

// 「2026年12月19日」「12月19日」
std::optional<Found> day_at(std::u32string_view text, std::size_t at) {
    Found found;
    found.year = number_with(text, at, kYearDigits, kYearDigits, U'年');
    const std::optional<int> month = number_with(text, at, 1, 2, U'月');
    const std::optional<int> day = month ? number_with(text, at, 1, 2, U'日') : std::nullopt;
    if (!day) return std::nullopt;
    found.month = *month;
    found.day = *day;
    found.end = at;
    return found;
}

// 「2027年3月」。日まで書いてあるものは含まない
std::optional<Found> month_at(std::u32string_view text, std::size_t at) {
    Found found;
    found.year = number_with(text, at, kYearDigits, kYearDigits, U'年');
    const std::optional<int> month = found.year ? number_with(text, at, 1, 2, U'月') : std::nullopt;
    if (!month || (at < text.size() && is_digit(text[at]))) return std::nullopt;
    found.month = *month;
    found.end = at;
    return found;
}

template <class Reader>
std::vector<Found> find_all(std::u32string_view text, Reader read_at) {
    std::vector<Found> all;
    for (std::size_t at = 0; at < text.size();) {
        const std::optional<Found> found = read_at(text, at);
        if (found) all.push_back(*found);
        at = found ? found->end : at + 1;
    }
    return all;
}

// 年の無い日付は、報告日から見て近い側の年に置く。暦に無い日付なら nullopt
std::optional<std::string> resolved(const Found& found, std::string_view reported_on) {
    constexpr std::int64_t kPastDays = 180; // これより前なら、翌年の日付とみなす
    const auto text_in = [&found](int year) {
        return std::format("{:04}-{:02}-{:02}", year, found.month, found.day);
    };
    const int report_year = date_parts(reported_on).year;
    std::string date = text_in(found.year.value_or(report_year));
    if (!is_date(date)) return std::nullopt;
    if (!found.year && day_number(reported_on) - day_number(date) >= kPastDays)
        date = text_in(report_year + 1);
    return is_date(date) ? std::optional(date) : std::nullopt;
}

// 短い文は何の予定か分からないので、話題の題を前に付ける
std::string with_context(const std::string& sentence, std::string_view topic) {
    constexpr std::size_t kLongestText = 110;
    constexpr std::size_t kClearUnits = 25;
    constexpr std::size_t kTopicHeadUnits = 10;
    if (js_length(sentence) >= kClearUnits ||
        sentence.starts_with(js::slice_units(topic, kTopicHeadUnits)))
        return clipped(sentence, kLongestText);
    return clipped(std::string(topic) + ": " + sentence, kLongestText);
}

} // namespace

std::vector<ScheduledEvent> scheduled_events(const TopicEntry& entry) {
    constexpr int kMonths = 12;
    if (!entry.topic) return {};
    const std::string topic = js::nfkc(*entry.topic);
    InsertionMap<ScheduledEvent> first_of; // 日付ごとに、最初の 1 文
    const auto add = [&](const std::string& date, Precision precision,
                         const std::string& sentence) {
        ScheduledEvent& event = first_of.at_or_new(date);
        if (!event.date.empty()) return;
        event = {.date = date,
                 .precision = precision,
                 .text = with_context(sentence, topic),
                 .genre = entry.genre,
                 .reported_on = entry.date,
                 .entry_key = entry.key};
    };
    const std::string body = js::nfkc(*entry.topic + "。" + entry.attention);
    for (const std::string& sentence : sentences_in(code_points(body))) {
        if (mentions_reaction(sentence)) continue;
        const std::u32string letters = code_points(sentence);
        std::set<std::string> months; // 日まで分かっている月
        for (const Found& found : find_all(letters, day_at)) {
            const std::optional<std::string> date = resolved(found, entry.date);
            if (!date || *date < entry.date) continue;
            months.insert(date->substr(0, kMonthTextBytes));
            add(*date, Precision::Day, sentence);
        }
        for (const Found& found : find_all(letters, month_at)) {
            const std::string month = std::format("{:04}-{:02}", *found.year, found.month);
            const bool is_month = found.month >= 1 && found.month <= kMonths;
            if (is_month && month > entry.date.substr(0, kMonthTextBytes) &&
                !months.contains(month))
                add(month, Precision::Month, sentence);
        }
    }
    std::vector<ScheduledEvent> events;
    for (const auto& item : first_of.items()) events.push_back(item.value);
    return events;
}

std::vector<CheckedEvent> check_past_events(
    std::span<const ScheduledEvent> events, std::span<const std::string> report_dates,
    const std::function<bool(std::string_view entry_key, std::string_view date)>& reappears_on) {
    std::vector<CheckedEvent> checked;
    for (const ScheduledEvent& event : events) {
        if (event.precision != Precision::Day || event.date > report_dates.back() ||
            event.date == event.reported_on)
            continue;
        std::vector<std::string> days{event.date, date_after(event.date, 1)};
        std::erase_if(days, [&](const std::string& day) {
            return !std::ranges::contains(report_dates, day) || day <= event.reported_on;
        });
        if (days.empty()) continue;
        checked.push_back(
            {.event = event, .has_reappeared = std::ranges::any_of(days, [&](const auto& day) {
                                 return reappears_on(event.entry_key, day);
                             })});
    }
    return checked;
}

} // namespace tendentia::morning
