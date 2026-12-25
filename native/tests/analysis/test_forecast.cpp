// Domain: trend-analysis
// 答えの分かる作り物のデータで、式が答えを幅の中に入れるかを確かめる
#include "analysis/amount.h"
#include "analysis/stay.h"
#include "testing.h"

#include <cmath>
#include <cstddef>
#include <random>

namespace {

using namespace tendentia::analysis;

// 標準の分布は実装ごとに値が違うので、使わない
double uniform(std::mt19937& random) { return static_cast<double>(random()) / 4294967296.0; }

StayCount draw(std::mt19937& random, double rate, int total) {
    StayCount count{.stayed = 0, .total = total};
    for (int i = 0; i < total; ++i) count.stayed += uniform(random) < rate ? 1 : 0;
    return count;
}

constexpr Segment kRising{
    .momentum = Momentum::Up, .group = GenreGroup::Works, .age = Age::Days3To6};
constexpr Segment kFalling{
    .momentum = Momentum::Down, .group = GenreGroup::News, .age = Age::FirstDay};

std::vector<DayAmount> series_with(std::mt19937& random, double slope, double noise, int days) {
    std::vector<DayAmount> series;
    const double level = 5 + 3 * uniform(random);
    for (int day = 0; day < days; ++day) {
        const double wobble = noise * (uniform(random) - 0.5);
        series.push_back({.day = day, .amount = std::exp(level + slope * day + wobble)});
    }
    return series;
}

} // namespace

TENDENTIA_TEST("残る確率: 90% の幅に、本当の割合がおよそ 9 割の回で入る") {
    std::mt19937 random(20261225);
    int inside = 0;
    constexpr int kTrials = 400;
    for (int trial = 0; trial < kTrials; ++trial) {
        const double rate = 0.05 + 0.9 * uniform(random);
        StayHistory history;
        history.add(kRising, 1, draw(random, rate, 60));
        const auto forecast = history.forecast(kRising, 1);
        TENDENTIA_CHECK(forecast.has_value() && forecast->sample_count == 60);
        inside += forecast->low <= rate && rate <= forecast->high ? 1 : 0;
    }
    TENDENTIA_CHECK(inside >= kTrials * 86 / 100 && inside <= kTrials * 95 / 100);
}

TENDENTIA_TEST("残る確率: 区分の件数が足りなければ粗い区分を使い、全部で 30 件無ければ出さない") {
    StayHistory history;
    history.add(kRising, 1, {.stayed = 9, .total = 10});
    TENDENTIA_CHECK_TEXT(history.forecast(kRising, 1).error().message,
                         "過去の話題が 10 件で、30 件に足りない");
    history.add(kFalling, 1, {.stayed = 10, .total = 40});
    const auto rising = history.forecast(kRising, 1);
    TENDENTIA_CHECK_TEXT(rising->basis, "全部の話題");
    TENDENTIA_CHECK(std::abs(rising->overall - 0.38) < 1e-9 && rising->sample_count == 50);
    const auto falling = history.forecast(kFalling, 1);
    TENDENTIA_CHECK_TEXT(falling->basis, "狭まっている・ニュース・出た日");
    TENDENTIA_CHECK(std::abs(falling->probability - (10 + 2 * 0.38) / 42) < 1e-9);
    TENDENTIA_CHECK(!history.forecast(kFalling, 3));
    TENDENTIA_CHECK_TEXT(history.forecast({}, 1)->basis, "全部の話題"); // 動きも日数も分からない
}

TENDENTIA_TEST("残る確率: 1 週間続いていれば、始まりが分からなくても日数の区分に入れる") {
    TENDENTIA_CHECK(age_of(7, false) == Age::Days7Up && age_of(6, false) == Age::Unknown);
    TENDENTIA_CHECK(age_of(0, true) == Age::FirstDay && age_of(3, true) == Age::Days3To6);
}

TENDENTIA_TEST("値の予測: 一定の割合で増える並びの傾きを見つけ、先へ行くほど弱める") {
    std::vector<DayAmount> doubling;
    for (int day = 0; day < 5; ++day) doubling.push_back({.day = day, .amount = std::exp2(day)});
    const double one_day = expected_log_change(doubling, 1).value();
    TENDENTIA_CHECK(std::abs(one_day - 0.8 * std::log(2.0)) < 1e-9);
    TENDENTIA_CHECK(std::abs(expected_log_change(doubling, 3).value() -
                             (0.8 + 0.64 + 0.512) * std::log(2.0)) < 1e-9);
    TENDENTIA_CHECK(!expected_log_change(std::span(doubling).first(2), 1));
    TENDENTIA_CHECK(direction_of(doubling, one_day) == Direction::Rising);
    TENDENTIA_CHECK(direction_of(doubling, 0) == Direction::Peak);
    TENDENTIA_CHECK(direction_of(std::span(doubling).first(1), 0) == Direction::Flat);
}

TENDENTIA_TEST("値の予測: 過去の外れ方から作った幅に、次の値がおよそ 9 割の回で入る") {
    std::mt19937 random(7);
    std::vector<std::vector<DayAmount>> past;
    for (int i = 0; i < 60; ++i)
        past.push_back(series_with(random, 0.2 * (uniform(random) - 0.5), 0.6, 20));
    const AmountErrors errors(past);
    int inside = 0;
    constexpr int kTrials = 400;
    for (int trial = 0; trial < kTrials; ++trial) {
        const std::vector<DayAmount> series =
            series_with(random, 0.2 * (uniform(random) - 0.5), 0.6, 16);
        const auto forecast = errors.forecast(std::span(series).first(15), 1);
        TENDENTIA_CHECK(forecast.has_value());
        inside += forecast->low <= series[15].amount && series[15].amount <= forecast->high ? 1 : 0;
    }
    TENDENTIA_CHECK(inside >= kTrials * 84 / 100 && inside <= kTrials * 96 / 100);
}

TENDENTIA_TEST("値の予測: 過去の答え合わせが 30 件無ければ、幅が作れないので出さない") {
    std::mt19937 random(7);
    const std::vector<std::vector<DayAmount>> past{series_with(random, 0, 0.1, 10)};
    TENDENTIA_CHECK_TEXT(AmountErrors(past).forecast(past[0], 1).error().message,
                         "過去の答え合わせが 7 件で、30 件に足りない");
}
