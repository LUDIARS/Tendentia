// Domain: trend-analysis
#include "analysis/outlook.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace tendentia::analysis {
namespace {

int weight_of(Momentum momentum) {
    switch (momentum) {
        case Momentum::Up: return 3;
        case Momentum::New: return 2;
        case Momentum::Same: return 1;
        case Momentum::Down:
        case Momentum::Unknown: return 0;
    }
    return 0;
}

bool is_wider(const TopicOutlook& a, const TopicOutlook& b) {
    const auto place = [](const TopicOutlook& outlook) {
        const Topic& topic = outlook.topic.topic;
        return std::tuple(-static_cast<std::int64_t>(topic.site_count),
                          -weight_of(outlook.topic.momentum), topic.best_rank);
    };
    return place(a) < place(b);
}

std::vector<AmountOutlook> amounts_of(const Topic& topic,
                                      const std::map<std::string, AmountSeries>& all_series) {
    std::vector<AmountOutlook> amounts;
    for (const auto& [source_id, last] : topic.amounts) {
        AmountOutlook& outlook = amounts.emplace_back(AmountOutlook{
            .source_id = source_id, .last = last, .direction = std::nullopt, .forecasts = {}});
        const auto source = all_series.find(source_id);
        if (source == all_series.end()) continue;
        const auto series = source->second.find(topic.key);
        if (series == source->second.end()) continue;
        if (const auto change = expected_log_change(series->second, 1))
            outlook.direction = direction_of(series->second, *change);
    }
    return amounts;
}

void place_forecast(TopicOutlook& outlook, RecordedForecast forecast) {
    if (forecast.subject == kStaySubject) {
        outlook.stay.emplace(forecast.horizon_days, std::move(forecast));
        return;
    }
    const auto amount =
        std::ranges::find(outlook.amounts, forecast.subject, &AmountOutlook::source_id);
    if (amount != outlook.amounts.end()) amount->forecasts.push_back(std::move(forecast));
}

} // namespace

std::optional<Outlook> read_outlook(lapilli::sqlite::Database& analysis) {
    const std::optional<TrendDay> day = last_day(analysis);
    if (!day) return std::nullopt;
    Outlook outlook{.day = *day,
                    .topics = {},
                    .stay_shortage = {},
                    .scores = scores_on(analysis, *day, false),
                    .replay_scores = scores_on(analysis, *day, true)};
    const auto all_series = amount_series(analysis, *day);
    std::map<std::string, std::size_t> places;
    for (RecordedTopic& topic : topics_on(analysis, *day)) {
        places.emplace(topic.topic.key, outlook.topics.size());
        std::vector<AmountOutlook> amounts = amounts_of(topic.topic, all_series);
        outlook.topics.push_back(
            {.topic = std::move(topic), .stay = {}, .amounts = std::move(amounts)});
    }
    for (RecordedForecast& forecast : forecasts_on(analysis, *day)) {
        const auto place = places.find(forecast.topic_key);
        if (place != places.end())
            place_forecast(outlook.topics[place->second], std::move(forecast));
    }
    const auto shortage = stay_history(analysis, *day).forecast({}, kHorizonDays.front());
    if (!shortage) outlook.stay_shortage = shortage.error().message;
    std::ranges::stable_sort(outlook.topics, is_wider);
    return outlook;
}

} // namespace tendentia::analysis
