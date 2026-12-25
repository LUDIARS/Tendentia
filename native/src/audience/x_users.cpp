// Domain: trend-analysis
#include "audience/x_users.h"

#include <algorithm>

namespace tendentia::audience {

ByAge<double> x_users() {
    ByAge<double> users{};
    std::ranges::transform(population(), x_usage(), users.begin(),
                           [](double people, const Rate& usage) { return people * usage.value; });
    return users;
}

ByAge<double> x_users(Draws& draws) {
    constexpr double kMarginToDeviation = 1.96; // 95% の誤差は、偏差の何倍か
    ByAge<double> users{};
    std::ranges::transform(
        population(), x_usage(), users.begin(), [&](double people, const Rate& usage) {
            const double wobble = draws.normal() * usage.margin;
            return people * std::clamp(usage.value + wobble / kMarginToDeviation, 0.0, 1.0);
        });
    return users;
}

} // namespace tendentia::audience
