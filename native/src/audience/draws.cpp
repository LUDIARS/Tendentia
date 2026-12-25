// Domain: trend-analysis
#include "audience/draws.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace tendentia::audience {

double Draws::uniform() {
    constexpr double kSteps = 4294967296.0; // mt19937 の値の数
    return (static_cast<double>(random_()) + 0.5) / kSteps;
}

double Draws::normal() {
    const double radius = std::sqrt(-2 * std::log(uniform()));
    return radius * std::cos(2 * std::numbers::pi * uniform());
}

// Marsaglia と Tsang の方法 (2000)。shape が 1 より小さいときは、1 足して引いてから縮める
double Draws::gamma(double shape) {
    if (shape < 1) {
        const double larger = gamma(shape + 1);
        return larger * std::pow(uniform(), 1 / shape);
    }
    const double d = shape - 1.0 / 3;
    const double c = 1 / std::sqrt(9 * d);
    while (true) {
        const double x = normal();
        const double root = 1 + c * x;
        if (root <= 0) continue;
        const double v = root * root * root;
        if (std::log(uniform()) < 0.5 * x * x + d * (1 - v + std::log(v))) return d * v;
    }
}

std::vector<double> Draws::shares(std::span<const double> counts) {
    std::vector<double> drawn(counts.size());
    std::ranges::transform(counts, drawn.begin(), [&](double count) { return gamma(count); });
    const double total = std::accumulate(drawn.begin(), drawn.end(), 0.0);
    for (double& share : drawn) share /= total;
    return drawn;
}

Range range_of(double value, std::vector<double> drawn) {
    std::ranges::sort(drawn);
    const auto at = [&](double ratio) {
        const auto last = static_cast<double>(drawn.size() - 1);
        return drawn.at(static_cast<std::size_t>(std::lround(ratio * last)));
    };
    return {.value = value, .low = std::min(value, at(0.05)), .high = std::max(value, at(0.95))};
}

} // namespace tendentia::audience
