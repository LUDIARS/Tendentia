// Domain: trend-analysis
#include "audience/reach.h"

#include "audience/draws.h"
#include "audience/x_users.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <utility>
#include <vector>

namespace tendentia::audience {
namespace {

ByAge<double> people_with(const ByAge<double>& users, const ByAge<double>& hobby, double drift) {
    ByAge<double> people{};
    for (std::size_t i = 0; i < kAgeBandCount; ++i)
        people.at(i) = users.at(i) * std::min(hobby.at(i) * drift, 1.0);
    return people;
}

double total_of(const ByAge<double>& people) {
    return std::accumulate(people.begin(), people.end(), 0.0);
}

Reach estimate(Hobby hobby) {
    const ByAge<double>& rates = hobby_rates(hobby);
    constexpr double kNinetyPercent = 1.645; // 90% の幅は、偏差の何倍か
    const double drift_deviation = std::log(1 + kHobbyDrift) / kNinetyPercent;
    Draws draws;
    std::vector<double> totals;
    ByAge<std::vector<double>> by_age;
    for (std::size_t i = 0; i < kDrawCount; ++i) {
        const double drift = std::exp(draws.normal() * drift_deviation);
        const ByAge<double> people = people_with(x_users(draws), rates, drift);
        totals.push_back(total_of(people));
        for (std::size_t age = 0; age < kAgeBandCount; ++age)
            by_age.at(age).push_back(people.at(age));
    }
    const ByAge<double> people = people_with(x_users(), rates, 1);
    Reach reach{
        .hobby = hobby, .people = range_of(total_of(people), std::move(totals)), .by_age = {}};
    for (std::size_t age = 0; age < kAgeBandCount; ++age)
        reach.by_age.at(age) = range_of(people.at(age), std::move(by_age.at(age)));
    return reach;
}

} // namespace

const Reach* reach_of(trend::Genre genre) {
    static const std::array<Reach, 4> all{estimate(Hobby::Game), estimate(Hobby::Manga),
                                          estimate(Hobby::Reading), estimate(Hobby::Music)};
    const std::optional<Hobby> hobby = hobby_of(genre);
    return hobby ? &all.at(static_cast<std::size_t>(*hobby)) : nullptr;
}

} // namespace tendentia::audience
