// Domain: trend-analysis
#include "analysis/stay.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace tendentia::analysis {
namespace {

struct MomentumNameView {
    Momentum momentum;
    std::string_view id;
    std::string_view label;
};
constexpr std::array kMomentumNames{
    MomentumNameView{Momentum::Unknown, "unknown", "動きは不明"},
    MomentumNameView{Momentum::New, "new", "今日から"},
    MomentumNameView{Momentum::Up, "up", "広がっている"},
    MomentumNameView{Momentum::Same, "same", "変わらない"},
    MomentumNameView{Momentum::Down, "down", "狭まっている"},
};

const MomentumNameView& name_of(Momentum momentum) {
    return *std::ranges::find(kMomentumNames, momentum, &MomentumNameView::momentum);
}

constexpr double kZ90 = 1.6448536269514722; // 両側 90%
constexpr double kPriorWeight = 2;          // 全体の割合を、2 件分だけ混ぜる

std::pair<double, double> wilson_interval(const StayCount& count) {
    const auto n = static_cast<double>(count.total);
    const double rate = static_cast<double>(count.stayed) / n;
    const double z2 = kZ90 * kZ90;
    const double center = (rate + z2 / (2 * n)) / (1 + z2 / n);
    const double half = kZ90 * std::sqrt(rate * (1 - rate) / n + z2 / (4 * n * n)) / (1 + z2 / n);
    return {std::max(0.0, center - half), std::min(1.0, center + half)};
}

using IsAlike = std::function<bool(const Segment&)>;

struct Step {
    std::string basis;
    IsAlike is_alike;
};

// 細かい区分から順に。分からない動きと日数は、区分に使わない
std::vector<Step> steps_for(const Segment& segment) {
    const std::string momentum(momentum_label(segment.momentum));
    const std::string group(group_label(segment.group));
    const std::string age(age_label(segment.age));
    const bool knows_momentum = segment.momentum != Momentum::Unknown;
    const bool knows_age = segment.age != Age::Unknown;
    std::vector<Step> steps;
    if (knows_momentum && knows_age) {
        steps.push_back({.basis = momentum + "・" + group + "・" + age,
                         .is_alike = [segment](const Segment& other) { return other == segment; }});
        steps.push_back(
            {.basis = momentum + "・" + age, .is_alike = [segment](const Segment& other) {
                 return other.momentum == segment.momentum && other.age == segment.age;
             }});
    }
    if (knows_age) {
        steps.push_back({.basis = age, .is_alike = [age = segment.age](const Segment& other) {
                             return other.age == age;
                         }});
    }
    steps.push_back({.basis = "全部の話題", .is_alike = [](const Segment&) { return true; }});
    return steps;
}

StayCount count_alike(const std::map<Segment, StayCount>& counts, const IsAlike& is_alike) {
    StayCount sum;
    for (const auto& [segment, count] : counts) {
        if (!is_alike(segment)) continue;
        sum.stayed += count.stayed;
        sum.total += count.total;
    }
    return sum;
}

} // namespace

std::string_view momentum_id(Momentum momentum) { return name_of(momentum).id; }
std::string_view momentum_label(Momentum momentum) { return name_of(momentum).label; }

Momentum momentum_from_id(std::string_view id) {
    const auto* const found = std::ranges::find(kMomentumNames, id, &MomentumNameView::id);
    return found == kMomentumNames.end() ? Momentum::Unknown : found->momentum;
}

GenreGroup group_of(trend::Genre genre) {
    using enum trend::Genre;
    switch (genre) {
        case General:
        case News:
        case Stock:
        case Global: return GenreGroup::News;
        case Tech:
        case Ai:
        case Gadget:
        case App: return GenreGroup::Tech;
        case Game:
        case Anime:
        case Manga:
        case Novel:
        case Book:
        case Music: return GenreGroup::Works;
        case Youth:
        case Celebrity:
        case Entertainment:
        case Fashion:
        case Meme: return GenreGroup::People;
        case Drink:
        case PackagedFood:
        case Food:
        case Restaurant:
        case Life: return GenreGroup::Living;
    }
    return GenreGroup::News;
}

std::string_view group_label(GenreGroup group) {
    switch (group) {
        case GenreGroup::News: return "ニュース";
        case GenreGroup::Tech: return "技術";
        case GenreGroup::Works: return "作品";
        case GenreGroup::People: return "人と流行";
        case GenreGroup::Living: return "食と暮らし";
    }
    return "";
}

Age age_of(std::int64_t days, bool is_start_known) {
    constexpr std::int64_t kOneWeek = 7;
    constexpr std::int64_t kThreeDays = 3;
    if (days >= kOneWeek) return Age::Days7Up; // 始まりが分からなくても、これより短くはない
    if (!is_start_known) return Age::Unknown;
    if (days >= kThreeDays) return Age::Days3To6;
    return days >= 1 ? Age::Days1To2 : Age::FirstDay;
}

std::string_view age_label(Age age) {
    switch (age) {
        case Age::Unknown: return "日数は不明";
        case Age::FirstDay: return "出た日";
        case Age::Days1To2: return "1〜2 日目";
        case Age::Days3To6: return "3〜6 日目";
        case Age::Days7Up: return "7 日目から";
    }
    return "";
}

void StayHistory::add(const Segment& segment, int horizon_days, const StayCount& count) {
    StayCount& kept = counts_[horizon_days][segment];
    kept.stayed += count.stayed;
    kept.total += count.total;
}

support::Expected<StayForecast> StayHistory::forecast(const Segment& segment,
                                                      int horizon_days) const {
    const auto found = counts_.find(horizon_days);
    const std::map<Segment, StayCount> none;
    const std::map<Segment, StayCount>& counts = found == counts_.end() ? none : found->second;
    const StayCount all = count_alike(counts, [](const Segment&) { return true; });
    if (all.total < kMinStaySamples) {
        return support::failure("過去の話題が " + std::to_string(all.total) + " 件で、" +
                                std::to_string(kMinStaySamples) + " 件に足りない");
    }
    const double overall = static_cast<double>(all.stayed) / static_cast<double>(all.total);
    for (Step& step : steps_for(segment)) {
        const StayCount count = count_alike(counts, step.is_alike);
        if (count.total < kMinStaySamples) continue;
        const auto [low, high] = wilson_interval(count);
        const double probability = (static_cast<double>(count.stayed) + kPriorWeight * overall) /
                                   (static_cast<double>(count.total) + kPriorWeight);
        return StayForecast{.probability = probability,
                            .low = std::min(low, probability),
                            .high = std::max(high, probability),
                            .overall = overall,
                            .sample_count = count.total,
                            .basis = std::move(step.basis)};
    }
    return support::failure("似た話題が足りない"); // 最後の区分は全部なので、ここには来ない
}

} // namespace tendentia::analysis
