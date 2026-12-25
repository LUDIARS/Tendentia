// Domain: trend-analysis
#include "analysis/amount.h"

#include "analysis/stay.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ranges>
#include <string>

namespace tendentia::analysis {
namespace {

constexpr double kDamping = 0.8;
constexpr std::int64_t kFitDays = 14;
constexpr std::size_t kMinPoints = 3;

double median(std::vector<double> values) {
    const std::size_t middle = values.size() / 2;
    std::ranges::nth_element(values, values.begin() + static_cast<std::ptrdiff_t>(middle));
    if (values.size() % 2 == 1) return values[middle];
    const double upper = values[middle];
    return (*std::max_element(values.begin(),
                              values.begin() + static_cast<std::ptrdiff_t>(middle)) +
            upper) /
           2;
}

double quantile(const std::vector<double>& sorted, double at) {
    const double place = at * static_cast<double>(sorted.size() - 1);
    const auto below = static_cast<std::size_t>(place);
    const std::size_t above = std::min(below + 1, sorted.size() - 1);
    return std::lerp(sorted[below], sorted[above], place - static_cast<double>(below));
}

} // namespace

std::optional<double> expected_log_change(std::span<const DayAmount> history, int horizon_days) {
    if (history.empty()) return std::nullopt;
    const std::int64_t first_day = history.back().day - kFitDays;
    const auto recent = std::ranges::subrange(
        std::ranges::find_if(history, [&](const DayAmount& at) { return at.day > first_day; }),
        history.end());
    if (static_cast<std::size_t>(std::ranges::ssize(recent)) < kMinPoints) return std::nullopt;
    std::vector<double> slopes;
    for (auto later = recent.begin(); later != recent.end(); ++later)
        for (auto earlier = recent.begin(); earlier != later; ++earlier)
            slopes.push_back(std::log(later->amount / earlier->amount) /
                             static_cast<double>(later->day - earlier->day));
    double weight = 0;
    for (int day = 1; day <= horizon_days; ++day) weight += std::pow(kDamping, day);
    return median(std::move(slopes)) * weight;
}

Direction direction_of(std::span<const DayAmount> history, double log_change) {
    constexpr double kClearChange = 0.1; // およそ 1 割
    constexpr double kNearTop = 0.9;
    if (log_change >= kClearChange) return Direction::Rising;
    if (log_change <= -kClearChange) return Direction::Falling;
    if (history.empty()) return Direction::Flat;
    const auto [least, most] = std::ranges::minmax(history, {}, &DayAmount::amount);
    const bool has_grown = least.amount < kNearTop * most.amount;
    return has_grown && history.back().amount >= kNearTop * most.amount ? Direction::Peak
                                                                        : Direction::Flat;
}

AmountErrors::AmountErrors(std::span<const std::vector<DayAmount>> all_series) {
    for (const std::vector<DayAmount>& series : all_series) add_series(series);
    for (auto& [horizon, errors] : errors_) std::ranges::sort(errors);
}

void AmountErrors::add_series(std::span<const DayAmount> series) {
    for (std::size_t origin = 0; origin < series.size(); ++origin) {
        const std::span<const DayAmount> known = series.first(origin + 1);
        for (const int horizon : kHorizonDays) {
            const auto actual = std::ranges::find(series.subspan(origin + 1),
                                                  series[origin].day + horizon, &DayAmount::day);
            if (actual == series.end()) continue;
            const std::optional<double> change = expected_log_change(known, horizon);
            if (change)
                errors_[horizon].push_back(std::log(actual->amount / series[origin].amount) -
                                           *change);
        }
    }
}

support::Expected<AmountForecast> AmountErrors::forecast(std::span<const DayAmount> history,
                                                         int horizon_days) const {
    constexpr double kLow = 0.05;
    constexpr double kHigh = 0.95;
    const std::optional<double> change = expected_log_change(history, horizon_days);
    if (!change) return support::failure("この話題の値が 3 日分そろっていない");
    const auto found = errors_.find(horizon_days);
    const std::int64_t count = found == errors_.end() ? 0 : std::ssize(found->second);
    if (count < kMinAmountSamples) {
        return support::failure("過去の答え合わせが " + std::to_string(count) + " 件で、" +
                                std::to_string(kMinAmountSamples) + " 件に足りない");
    }
    const std::vector<double>& errors = found->second;
    const double last = history.back().amount;
    const double amount = last * std::exp(*change);
    return AmountForecast{.amount = amount,
                          .low = std::min(amount, amount * std::exp(quantile(errors, kLow))),
                          .high = std::max(amount, amount * std::exp(quantile(errors, kHigh))),
                          .last = last,
                          .sample_count = count};
}

} // namespace tendentia::analysis
