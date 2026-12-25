// Domain: trend-analysis
#include "morning/next_day.h"

#include "morning/daily_report.h"
#include "morning/insertion_map.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <set>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

constexpr std::int64_t kWeek = 7;
constexpr std::array<std::string_view, 3> kBuckets{"1日目", "2日目", "3日以上"};

// 3 日以上はまとめる (件数が足りないため)
std::size_t bucket_of(std::int64_t streak) {
    return static_cast<std::size_t>(std::clamp<std::int64_t>(streak, 1, std::ssize(kBuckets)) - 1);
}

const GenreDay* cell_on(std::span<const GenreDay> cells, std::string_view date,
                        std::string_view genre) {
    const GenreDay* found = nullptr; // 同じ分野が 2 つあれば、後のもの
    for (const GenreDay& cell : cells)
        if (cell.date == date && cell.genre == genre) found = &cell;
    return found;
}

struct Appearance {
    std::string genre;
    std::string term;
    std::set<std::string, std::less<>> days;
};

bool is_weekly(const std::set<std::string, std::less<>>& days) {
    const std::int64_t first = day_number(*days.begin());
    return days.size() >= 2 && std::ranges::all_of(days, [first](const std::string& day) {
               return (day_number(day) - first) % kWeek == 0;
           });
}

} // namespace

std::vector<ContinuationRate> continuation_rates(std::span<const GenreDay> cells,
                                                 std::span<const std::string> report_dates) {
    std::vector<ContinuationRate> rates;
    for (const std::string_view bucket : kBuckets)
        rates.push_back({.bucket = std::string(bucket), .observed = 0, .continued = 0});
    for (const GenreDay& cell : cells) {
        if (cell.state == CellState::Missing) continue;
        const std::string tomorrow = date_after(cell.date, 1);
        if (!std::ranges::contains(report_dates, tomorrow)) continue;
        const GenreDay* const next = cell_on(cells, tomorrow, cell.genre);
        if (next == nullptr) continue;
        ContinuationRate& rate = rates[bucket_of(cell.streak)];
        ++rate.observed;
        if (next->state == CellState::Continued && next->streak == cell.streak + 1)
            ++rate.continued;
    }
    std::erase_if(rates, [](const ContinuationRate& rate) { return rate.observed == 0; });
    return rates;
}

std::vector<TopicProspect> prospects(std::span<const GenreDay> cells,
                                     std::span<const ContinuationRate> rates,
                                     std::string_view latest_date) {
    std::vector<TopicProspect> topics;
    for (const GenreDay& cell : cells) {
        if (cell.date != latest_date || !cell.topic) continue;
        TopicProspect prospect{.genre = cell.genre,
                               .topic = *cell.topic,
                               .streak = cell.streak,
                               .basis = std::nullopt};
        const auto basis =
            std::ranges::find(rates, kBuckets[bucket_of(cell.streak)], &ContinuationRate::bucket);
        if (basis != rates.end()) prospect.basis = *basis;
        topics.push_back(std::move(prospect));
    }
    std::ranges::stable_sort(topics, std::greater{}, [](const TopicProspect& topic) {
        return std::pair(topic.streak, topic.basis ? topic.basis->rate() : 0.0);
    });
    return topics;
}

std::vector<GenreHistory> genre_histories(std::span<const GenreDay> cells) {
    InsertionMap<GenreHistory> histories;
    for (const GenreDay& cell : cells) {
        GenreHistory& history = histories.at_or_new(cell.genre);
        history.genre = cell.genre;
        if (cell.state == CellState::Missing) {
            ++history.missing_days;
            continue;
        }
        ++history.topic_days;
        if (cell.state == CellState::Continued) ++history.continued_days;
        history.longest_streak = std::max(history.longest_streak, cell.streak);
    }
    std::vector<GenreHistory> all;
    for (const auto& item : histories.items()) all.push_back(item.value);
    return all;
}

std::vector<WeeklyWord> weekly_words(std::span<const TopicEntry> entries,
                                     std::string_view latest_date) {
    InsertionMap<Appearance> seen;
    for (const TopicEntry& entry : entries) {
        if (!entry.topic) continue;
        for (const std::string& term : entry.terms.strong) {
            Appearance& appearance = seen.at_or_new(entry.genre + '\n' + term);
            appearance.genre = entry.genre;
            appearance.term = term;
            appearance.days.insert(entry.date);
        }
    }
    std::vector<WeeklyWord> weekly;
    for (const auto& item : seen.items()) {
        const auto& [genre, term, days] = item.value;
        if (!is_weekly(days)) continue;
        const std::string& last = *days.rbegin();
        const std::int64_t weeks = (day_number(latest_date) - day_number(last)) / kWeek + 1;
        weekly.push_back({.genre = genre,
                          .term = term,
                          .weekday = std::string(weekday_of(last)),
                          .seen_on = {days.begin(), days.end()},
                          .next_date = date_after(last, weeks * kWeek)});
    }
    std::ranges::stable_sort(weekly, {}, [](const WeeklyWord& word) {
        return std::pair(std::string_view(word.next_date), std::string_view(word.genre));
    });
    return weekly;
}

std::string_view weekday_of(std::string_view date) {
    constexpr std::array<std::string_view, kWeek> kNames{"日", "月", "火", "水", "木", "金", "土"};
    const std::chrono::sys_days day{std::chrono::days(day_number(date))};
    return kNames.at(std::chrono::weekday(day).c_encoding());
}

} // namespace tendentia::morning
