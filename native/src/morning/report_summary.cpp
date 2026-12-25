// Domain: trend-analysis
#include "morning/report_summary.h"

#include <portus/web/text/lower_case.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

constexpr std::size_t kMonthTextBytes = 7;

std::vector<TopicEntry> flattened(const std::vector<DailyReport>& reports) {
    std::vector<TopicEntry> entries;
    for (const DailyReport& report : reports) {
        for (const ReportEntry& entry : report.entries) {
            TopicEntry flat;
            flat.key = std::format("{}#{:02}", report.date, entry.number);
            flat.date = report.date;
            flat.number = entry.number;
            flat.genre = entry.genre;
            if (entry.topic) flat.topic = without_personal(*entry.topic);
            flat.attention = without_personal(entry.attention.value_or(""));
            flat.terms = extract_terms(flat.topic.value_or(""), flat.attention);
            entries.push_back(std::move(flat));
        }
    }
    return entries;
}

std::vector<std::string> dates_missing_in(const std::vector<std::string>& dates) {
    std::vector<std::string> missing;
    for (std::string date = dates.front(); date < dates.back(); date = date_after(date, 1))
        if (!std::ranges::contains(dates, date)) missing.push_back(date);
    return missing;
}

std::vector<DayTotals> totals_by_day(const std::vector<DailyReport>& reports,
                                     const std::vector<GenreDay>& cells) {
    std::vector<DayTotals> days;
    for (const DailyReport& report : reports) {
        DayTotals day{
            .date = report.date,
            .topics = 0,
            .missing_genres = {},
            .continued = 0,
            .voice_count = report.voice_count,
            .sources = count_sources(report),
            .has_used_x = report.method.contains("X検索") || report.method.contains("Xコネクタ")};
        for (const GenreDay& cell : cells) {
            if (cell.date != report.date) continue;
            if (cell.state == CellState::Missing) {
                day.missing_genres.push_back(cell.genre);
                continue;
            }
            ++day.topics;
            if (cell.state == CellState::Continued) ++day.continued;
        }
        days.push_back(std::move(day));
    }
    return days;
}

std::vector<GenreRow> genre_rows(const std::vector<GenreDay>& cells, const DailyReport& latest) {
    std::map<std::string, std::int64_t, std::less<>> numbers;
    for (const ReportEntry& entry : latest.entries) numbers[entry.genre] = entry.number;
    std::vector<GenreRow> rows;
    for (GenreHistory& history : genre_histories(cells)) {
        const auto number = numbers.find(history.genre);
        rows.push_back(
            {.number = number == numbers.end() ? std::nullopt : std::optional(number->second),
             .history = std::move(history)});
    }
    std::ranges::stable_sort(rows, {}, [](const GenreRow& row) {
        constexpr std::int64_t kLast = 99; // 最新の報告に無い分野は、終わりに置く
        return row.number ? *row.number : kLast;
    });
    return rows;
}

std::vector<RecurringName> recurring_in(const std::vector<TopicEntry>& entries,
                                        const TermFilters& filters) {
    constexpr std::size_t kMinDays = 3;
    InsertionMap<RecurringName> seen;
    for (const TopicEntry& entry : entries) {
        if (!entry.topic) continue;
        for (const std::string& term : usable_terms(entry, filters).strong) {
            RecurringName& name = seen.at_or_new(term);
            name.term = term;
            if (!std::ranges::contains(name.days, entry.date)) name.days.push_back(entry.date);
            if (!std::ranges::contains(name.genres, entry.genre))
                name.genres.push_back(entry.genre);
        }
    }
    std::vector<RecurringName> names;
    for (const auto& item : seen.items())
        if (item.value.days.size() >= kMinDays) names.push_back(item.value);
    std::ranges::sort(names, [](const RecurringName& a, const RecurringName& b) {
        return std::tuple(b.days.size(), b.genres.size(), std::string_view(a.term)) <
               std::tuple(a.days.size(), a.genres.size(), std::string_view(b.term));
    });
    return names;
}

std::vector<FixtureWord> fixture_words(const TermFilters& filters) {
    std::vector<FixtureWord> words;
    for (const auto& genre : filters.fixtures.items()) {
        const std::string genre_name = portus::web::js::to_lower_case(genre.key);
        for (const auto& term : genre.value.items()) {
            words.push_back({.genre = genre.key,
                             .term = term.key,
                             .days = term.value,
                             .is_generic = filters.generic.contains(term.key) ||
                                           genre_name.contains(term.key)});
        }
    }
    std::ranges::stable_sort(words, std::greater{}, &FixtureWord::days);
    return words;
}

std::vector<ScheduledEvent> all_events(const std::vector<TopicEntry>& entries) {
    std::vector<ScheduledEvent> events;
    for (const TopicEntry& entry : entries) {
        std::vector<ScheduledEvent> found = scheduled_events(entry);
        std::ranges::move(found, std::back_inserter(events));
    }
    return events;
}

std::vector<ScheduledEvent> events_from(const std::vector<ScheduledEvent>& events,
                                        const std::string& latest_date) {
    std::vector<ScheduledEvent> upcoming;
    for (const ScheduledEvent& event : events) {
        const bool is_month = event.precision == Precision::Month;
        if (event.date >= (is_month ? latest_date.substr(0, kMonthTextBytes) : latest_date))
            upcoming.push_back(event);
    }
    std::ranges::stable_sort(upcoming, {}, [](const ScheduledEvent& event) {
        return std::pair(std::string_view(event.date), std::string_view(event.genre));
    });
    return upcoming;
}

std::vector<CheckedEvent> past_events_in(const std::vector<ScheduledEvent>& events,
                                         const std::vector<TopicEntry>& entries,
                                         const std::vector<std::string>& report_dates,
                                         const TermFilters& filters) {
    const auto reappears_on = [&](std::string_view entry_key, std::string_view date) {
        const auto origin = std::ranges::find(entries, entry_key, &TopicEntry::key);
        const Terms terms = usable_terms(*origin, filters);
        return std::ranges::any_of(entries, [&](const TopicEntry& entry) {
            return entry.date == date && entry.topic &&
                   !shared_terms(terms, usable_terms(entry, filters)).empty();
        });
    };
    return check_past_events(events, report_dates, reappears_on);
}

} // namespace

ReportSummary summarize(const std::vector<DailyReport>& reports) {
    constexpr std::size_t kTopPublications = 12;
    ReportSummary summary;
    summary.entries = std::make_unique<const std::vector<TopicEntry>>(flattened(reports));
    const std::vector<TopicEntry>& entries = *summary.entries;
    for (const DailyReport& report : reports) summary.report_dates.push_back(report.date);
    const std::string& latest = summary.latest_date();
    const TermFilters filters = find_filters(entries);
    TopicLinks links = link_topics(entries, filters);
    const std::vector<ScheduledEvent> events = all_events(entries);

    summary.missing_dates = dates_missing_in(summary.report_dates);
    summary.cells = genre_days(entries, links.links);
    summary.threads = std::move(links.threads);
    summary.days = totals_by_day(reports, summary.cells);
    summary.genres = genre_rows(summary.cells, reports.back());
    summary.recurring_names = recurring_in(entries, filters);
    summary.fixtures = fixture_words(filters);
    summary.upcoming = events_from(events, latest);
    summary.past_events = past_events_in(events, entries, summary.report_dates, filters);
    summary.rates = continuation_rates(summary.cells, summary.report_dates);
    summary.tomorrow = prospects(summary.cells, summary.rates, latest);
    summary.weekly = weekly_words(entries, latest);
    summary.publications = top_publications(reports, kTopPublications);
    return summary;
}

} // namespace tendentia::morning
