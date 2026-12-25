// Domain: trend-analysis
#include "morning/report_summary.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace tendentia::morning {
namespace {

using portus::Json;

Json number_or_null(const std::optional<std::int64_t>& number) {
    return number ? Json(*number) : Json();
}
Json text_or_null(const std::optional<std::string>& text) { return text ? Json(*text) : Json(); }

template <class Range, class ToJson>
Json list_of(const Range& items, ToJson to_item) {
    Json list = Json::array();
    for (const auto& item : items) list.push_back(to_item(item));
    return list;
}
Json texts(const std::vector<std::string>& items) {
    return list_of(items, [](const std::string& text) { return Json(text); });
}

Json day_json(const DayTotals& day) {
    return Json::object({{"date", day.date},
                         {"topics", day.topics},
                         {"missingGenres", texts(day.missing_genres)},
                         {"continued", day.continued},
                         {"voiceCount", number_or_null(day.voice_count)},
                         {"xSources", day.sources.x},
                         {"webSources", day.sources.web},
                         {"usedX", day.has_used_x}});
}

Json genre_json(const GenreRow& row) {
    return Json::object({{"no", number_or_null(row.number)},
                         {"genre", row.history.genre},
                         {"topicDays", row.history.topic_days},
                         {"continuedDays", row.history.continued_days},
                         {"missingDays", row.history.missing_days},
                         {"longestStreak", row.history.longest_streak}});
}

const char* state_name(CellState state) {
    switch (state) {
        case CellState::New: return "new";
        case CellState::Continued: return "continued";
        case CellState::Missing: return "missing";
    }
    return "missing";
}

Json cell_json(const GenreDay& cell) {
    return Json::object({{"date", cell.date},
                         {"genre", cell.genre},
                         {"state", state_name(cell.state)},
                         {"streak", cell.streak},
                         {"topic", text_or_null(cell.topic)}});
}

Json thread_json(const TopicThread& thread, const std::string& latest_date) {
    return Json::object({{"label", texts(thread.label)},
                         {"days", texts(thread.days)},
                         {"firstDate", thread.days.front()},
                         {"lastDate", thread.days.back()},
                         {"genres", texts(thread.genres)},
                         {"entries", list_of(thread.entries,
                                             [](const TopicEntry* entry) {
                                                 return Json::object(
                                                     {{"key", entry->key},
                                                      {"date", entry->date},
                                                      {"genre", entry->genre},
                                                      {"topic", text_or_null(entry->topic)}});
                                             })},
                         {"dayCount", thread.days.size()},
                         {"active", thread.days.back() == latest_date}});
}

Json event_json(const ScheduledEvent& event) {
    return Json::object({{"date", event.date},
                         {"precision", event.precision == Precision::Day ? "day" : "month"},
                         {"text", event.text},
                         {"genre", event.genre},
                         {"reportedOn", event.reported_on},
                         {"entryKey", event.entry_key}});
}

Json schedule_json(const ReportSummary& summary) {
    const auto reappeared =
        std::ranges::count(summary.past_events, true, &CheckedEvent::has_reappeared);
    return Json::object(
        {{"upcoming", list_of(summary.upcoming, event_json)},
         {"pastCheck",
          Json::object({{"checked", summary.past_events.size()},
                        {"reappeared", reappeared},
                        {"items", list_of(summary.past_events, [](const CheckedEvent& checked) {
                             Json item = event_json(checked.event);
                             item.set("reappeared", checked.has_reappeared);
                             return item;
                         })}})}});
}

Json outlook_json(const ReportSummary& summary) {
    const auto rate_json = [](const ContinuationRate& rate) {
        return Json::object({{"bucket", rate.bucket},
                             {"observed", rate.observed},
                             {"continued", rate.continued},
                             {"rate", rate.rate()}});
    };
    const auto prospect_json = [](const TopicProspect& topic) {
        return Json::object({{"genre", topic.genre},
                             {"topic", topic.topic},
                             {"streak", topic.streak},
                             {"rate", topic.basis ? Json(topic.basis->rate()) : Json()},
                             {"observed", topic.basis ? topic.basis->observed : 0}});
    };
    const auto weekly_json = [](const WeeklyWord& word) {
        return Json::object({{"genre", word.genre},
                             {"term", word.term},
                             {"weekday", word.weekday},
                             {"seenOn", texts(word.seen_on)},
                             {"nextDate", word.next_date}});
    };
    return Json::object({{"rates", list_of(summary.rates, rate_json)},
                         {"tomorrow", list_of(summary.tomorrow, prospect_json)},
                         {"weekly", list_of(summary.weekly, weekly_json)}});
}

} // namespace

Json to_json(const ReportSummary& summary) {
    const std::string& latest = summary.latest_date();
    const auto name_json = [](const RecurringName& name) {
        return Json::object(
            {{"term", name.term}, {"days", texts(name.days)}, {"genres", texts(name.genres)}});
    };
    const auto fixture_json = [](const FixtureWord& word) {
        return Json::object({{"genre", word.genre},
                             {"term", word.term},
                             {"days", word.days},
                             {"generic", word.is_generic}});
    };
    const auto publication_json = [](const Publication& publication) {
        return Json::object({{"host", publication.host},
                             {"count", publication.count},
                             {"genres", texts(publication.genres)}});
    };
    return Json::object({{"firstDate", summary.report_dates.front()},
                         {"latestDate", latest},
                         {"reportCount", summary.report_dates.size()},
                         {"missingDates", texts(summary.missing_dates)},
                         {"days", list_of(summary.days, day_json)},
                         {"genres", list_of(summary.genres, genre_json)},
                         {"cells", list_of(summary.cells, cell_json)},
                         {"threads", list_of(summary.threads,
                                             [&latest](const TopicThread& thread) {
                                                 return thread_json(thread, latest);
                                             })},
                         {"recurringNames", list_of(summary.recurring_names, name_json)},
                         {"fixtures", list_of(summary.fixtures, fixture_json)},
                         {"schedule", schedule_json(summary)},
                         {"outlook", outlook_json(summary)},
                         {"publications", list_of(summary.publications, publication_json)}});
}

} // namespace tendentia::morning
