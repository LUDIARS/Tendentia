// Domain: trend-analysis
#include "audience/age_mix.h"

#include "audience/draws.h"
#include "audience/x_users.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace tendentia::audience {
namespace {

constexpr double kSmoothing = 0.5; // ふだんの標本に 0 件の年代があっても、割れるようにする
// 偏りは「ふだんと同じ 1 倍」から始め、この人数分の見込みがそろうまで大きく動かさない
//   年代を書く人の少ない年代で、0 件や 1 件から大きな偏りを言わないため
constexpr double kPriorPeople = 1;

ByAge<double> smoothed(const AgeCounts& counts) {
    ByAge<double> all{};
    std::ranges::transform(counts, all.begin(), [](std::int64_t count) {
        return static_cast<double>(count) + kSmoothing;
    });
    return all;
}

ByAge<double> scaled_to_one(ByAge<double> parts) {
    const double total = std::accumulate(parts.begin(), parts.end(), 0.0);
    for (double& part : parts) part /= total;
    return parts;
}

// 話題の標本の人数を、ふだんの割合から見込んだ人数で割る
//   draws があれば、話題の標本に当たる人数の偶然の分だけ揺らす
ByAge<double> lift_of(const AgeCounts& topic, std::span<const double> usual_shares, Draws* draws) {
    const auto declared =
        static_cast<double>(std::accumulate(topic.begin(), topic.end(), std::int64_t{0}));
    ByAge<double> lift{};
    std::ranges::transform(topic, usual_shares, lift.begin(),
                           [&](std::int64_t count, double share) {
                               const double people = static_cast<double>(count) + kPriorPeople;
                               return (draws == nullptr ? people : draws->gamma(people)) /
                                      (declared * share + kPriorPeople);
                           });
    return lift;
}

ByAge<double> share_of(const ByAge<double>& users, const ByAge<double>& lift) {
    ByAge<double> share{};
    std::ranges::transform(users, lift, share.begin(), std::multiplies<>());
    return scaled_to_one(share);
}

class DrawnByAge {
public:
    void add(const ByAge<double>& values) {
        for (std::size_t i = 0; i < kAgeBandCount; ++i) drawn_.at(i).push_back(values.at(i));
    }
    [[nodiscard]] ByAge<Range> ranges(const ByAge<double>& values) && {
        ByAge<Range> all{};
        for (std::size_t i = 0; i < kAgeBandCount; ++i)
            all.at(i) = range_of(values.at(i), std::move(drawn_.at(i)));
        return all;
    }

private:
    ByAge<std::vector<double>> drawn_;
};

} // namespace

support::Expected<AgeMix> age_mix(const AgeCounts& topic, const AgeCounts& usual) {
    const std::int64_t declared = std::accumulate(topic.begin(), topic.end(), std::int64_t{0});
    const std::int64_t usually = std::accumulate(usual.begin(), usual.end(), std::int64_t{0});
    if (declared < kMinDeclared) {
        return support::failure(
            std::format("年代を書いた人が {} 人で、{} 人に足りない", declared, kMinDeclared));
    }
    if (usually < kMinDeclared) {
        return support::failure(std::format(
            "ふだんの標本で年代を書いた人が {} 人で、{} 人に足りない", usually, kMinDeclared));
    }
    const ByAge<double> usual_counts = smoothed(usual);
    const ByAge<double> lift = lift_of(topic, scaled_to_one(usual_counts), nullptr);
    Draws draws;
    DrawnByAge drawn_shares;
    DrawnByAge drawn_lifts;
    for (std::size_t i = 0; i < kDrawCount; ++i) {
        const std::vector<double> usual_shares = draws.shares(usual_counts);
        const ByAge<double> one_lift = lift_of(topic, usual_shares, &draws);
        drawn_shares.add(share_of(x_users(draws), one_lift));
        drawn_lifts.add(one_lift);
    }
    return AgeMix{.share = std::move(drawn_shares).ranges(share_of(x_users(), lift)),
                  .lift = std::move(drawn_lifts).ranges(lift),
                  .declared = declared};
}

const ByAge<Range>& usual_mix() {
    static const ByAge<Range> usual = [] {
        Draws draws;
        DrawnByAge drawn;
        for (std::size_t i = 0; i < kDrawCount; ++i) drawn.add(scaled_to_one(x_users(draws)));
        return std::move(drawn).ranges(scaled_to_one(x_users()));
    }();
    return usual;
}

std::optional<Range> group_lift(const GroupCount& topic, const GroupCount& usual) {
    if (topic.members < kMinMembers || usual.members < kMinMembers) return std::nullopt;
    const auto counts_of = [](const GroupCount& count) {
        return std::array<double, 2>{
            static_cast<double>(count.members) + kSmoothing,
            static_cast<double>(count.profiles - count.members) + kSmoothing};
    };
    const std::array<double, 2> in_topic = counts_of(topic);
    const std::array<double, 2> usually = counts_of(usual);
    const auto ratio = [](const auto& counts) { return counts[0] / (counts[0] + counts[1]); };
    Draws draws;
    std::vector<double> drawn(kDrawCount);
    for (double& lift : drawn) {
        const std::vector<double> one = draws.shares(in_topic);
        lift = one.front() / draws.shares(usually).front();
    }
    return range_of(ratio(in_topic) / ratio(usually), std::move(drawn));
}

} // namespace tendentia::audience
