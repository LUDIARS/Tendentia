// Domain: trend-crawler
#include "screens/treemap.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace tendentia::screens {
namespace {

struct Area {
    std::size_t index = 0;
    double size = 0;
};

// 1 列に並べたときの、最も細長い比 (1 が正方形)
double worst_ratio(std::span<const Area> row, double side) {
    const double sum =
        std::accumulate(row.begin(), row.end(), 0.0,
                        [](double total, const Area& area) { return total + area.size; });
    if (sum <= 0 || side <= 0) return std::numeric_limits<double>::infinity();
    const auto [least, most] = std::ranges::minmax_element(row, {}, &Area::size);
    const double side_squared = side * side;
    return std::max(side_squared * most->size / (sum * sum),
                    sum * sum / (side_squared * least->size));
}

// 短い辺に沿って 1 列置き、残りの枠を返す
Rect place_row(std::span<const Area> row, const Rect& rest, std::vector<Cell>& placed) {
    double row_area = 0;
    for (const Area& area : row) row_area += area.size;
    const bool is_column = rest.width >= rest.height;
    const double side = is_column ? rest.height : rest.width;
    const double depth = side > 0 ? row_area / side : 0;
    double offset = 0;
    for (const Area& area : row) {
        const double length = depth > 0 ? area.size / depth : 0;
        placed.push_back(
            {.index = area.index,
             .rect =
                 is_column
                     ? Rect{.x = rest.x, .y = rest.y + offset, .width = depth, .height = length}
                     : Rect{.x = rest.x + offset, .y = rest.y, .width = length, .height = depth}});
        offset += length;
    }
    Rect next = rest;
    if (is_column) {
        next.x += depth;
        next.width = std::max(0.0, rest.width - depth);
    } else {
        next.y += depth;
        next.height = std::max(0.0, rest.height - depth);
    }
    return next;
}

} // namespace

std::vector<Cell> squarify(std::span<const double> weights, const Rect& frame) {
    std::vector<Area> areas;
    double total = 0;
    for (std::size_t index = 0; index < weights.size(); ++index) {
        if (!std::isfinite(weights[index]) || weights[index] <= 0) continue;
        areas.push_back({.index = index, .size = weights[index]});
        total += weights[index];
    }
    std::vector<Cell> placed;
    if (areas.empty() || frame.width <= 0 || frame.height <= 0) return placed;
    std::ranges::stable_sort(areas, std::ranges::greater(), &Area::size);
    const double scale = frame.width * frame.height / total;
    for (Area& area : areas) area.size *= scale;

    placed.reserve(areas.size());
    Rect rest = frame;
    const std::span<const Area> queue(areas);
    std::size_t start = 0;
    for (std::size_t end = 1; end <= queue.size(); ++end) {
        const std::span<const Area> row = queue.subspan(start, end - start);
        const double side = std::min(rest.width, rest.height);
        const bool fits = end < queue.size() && worst_ratio(queue.subspan(start, row.size() + 1),
                                                            side) <= worst_ratio(row, side);
        if (fits) continue; // 次も同じ列に入れたほうが、正方形に近い
        rest = place_row(row, rest, placed);
        start = end;
    }
    return placed;
}

std::vector<Cell> squarify_readable(std::span<const double> weights, const Rect& frame,
                                    std::size_t count, const MinSize& min) {
    for (std::size_t tried = std::min(count, weights.size()); tried > 1; --tried) {
        std::vector<Cell> placed = squarify(weights.first(tried), frame);
        const bool is_readable = std::ranges::all_of(placed, [&](const Cell& cell) {
            return cell.rect.width >= min.width && cell.rect.height >= min.height;
        });
        if (is_readable) return placed;
    }
    return squarify(weights.first(std::min<std::size_t>(1, weights.size())), frame);
}

} // namespace tendentia::screens
