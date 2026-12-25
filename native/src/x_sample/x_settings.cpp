// Domain: trend-analysis
#include "x_sample/x_settings.h"

#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

namespace tendentia::x_sample {
namespace {

using portus::Json;

struct AmountView {
    const char* name;
    std::string_view label;
    int least;
    int most;
    int XSettings::* place;
};
constexpr std::array<AmountView, 4> kAmounts{{
    {"topicsPerDay", "標本を取る話題", 0, 20, &XSettings::topics_per_day},
    {"postsPerTopic", "1 話題の標本", 40, 400, &XSettings::posts_per_topic},
    {"usualPerWeek", "ふだんの標本", 0, 2'000, &XSettings::usual_per_week},
    {"countedTopics", "件数を見る話題", 0, 200, &XSettings::counted_topics},
}};

std::optional<int> read_whole(const Json& written, int least, int most) {
    const double number = written.as_number();
    if (!written.is_number() || std::trunc(number) != number || number < least || number > most)
        return std::nullopt;
    return static_cast<int>(number);
}

} // namespace

support::Expected<XSettings> read_x_settings(const Json& written) {
    constexpr int kMostDollars = 1'000;
    XSettings settings;
    if (!written.at("enabled").is_bool()) return support::failure("X から取るかの入切がありません");
    settings.is_enabled = written.at("enabled").as_bool();
    if (const Json& cap = written.at("monthlyCapDollars"); !cap.is_null()) {
        settings.monthly_cap_dollars = read_whole(cap, 1, kMostDollars);
        if (!settings.monthly_cap_dollars)
            return support::failure("月の上限額は 1〜1000 ドルの整数で入力してください");
    }
    if (settings.is_enabled && !settings.monthly_cap_dollars)
        return support::failure("X から取るには、月の上限額を入力してください");
    for (const AmountView& amount : kAmounts) {
        const auto number = read_whole(written.at(amount.name), amount.least, amount.most);
        if (!number) {
            return support::failure(std::format("{}は {}〜{} の整数で入力してください",
                                                amount.label, amount.least, amount.most));
        }
        settings.*amount.place = *number;
    }
    return settings;
}

Json to_json(const XSettings& settings) {
    Json written = Json::object(
        {{"enabled", settings.is_enabled},
         {"monthlyCapDollars",
          settings.monthly_cap_dollars ? Json(*settings.monthly_cap_dollars) : Json(nullptr)}});
    for (const AmountView& amount : kAmounts) written.set(amount.name, settings.*amount.place);
    return written;
}

MicroDollars monthly_cost(const XSettings& settings) {
    constexpr std::int64_t kDays = 30;
    constexpr std::int64_t kDaysInWeek = 7;
    const std::int64_t topic_posts =
        std::int64_t{settings.topics_per_day} * settings.posts_per_topic * kDays;
    const std::int64_t usual_posts = std::int64_t{settings.usual_per_week} * kDays / kDaysInWeek;
    return (topic_posts + usual_posts) * (kPostPrice + kProfilePrice) +
           settings.counted_topics * kDays * kCountPrice;
}

} // namespace tendentia::x_sample
