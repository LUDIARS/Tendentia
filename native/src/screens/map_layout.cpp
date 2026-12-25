// Domain: trend-crawler
#include "screens/map_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace tendentia::screens {
namespace {

constexpr std::size_t kWordsPerBlock = 6;
constexpr std::size_t kWordsInSingleBlock = 24; // ジャンルを 1 つに絞ったとき
constexpr double kHeaderHeight = 22;
constexpr double kBlockGap = 2;
constexpr double kWordGap = 1;
constexpr double kMinWordArea = 2'400; // これより狭くなるなら、並べる数を減らす
constexpr MinSize kMinWord{.width = 56, .height = 30};

struct Block {
    trend::Genre genre = trend::Genre::General;
    std::vector<std::size_t> tiles; // 興味の強い順
    double weight = 0;
};

Rect inset(const Rect& rect, double by) {
    return {.x = rect.x + by,
            .y = rect.y + by,
            .width = std::max(0.0, rect.width - by * 2),
            .height = std::max(0.0, rect.height - by * 2)};
}

double median(std::vector<double> values) {
    std::ranges::sort(values);
    const std::size_t middle = values.size() / 2;
    return values.size() % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2;
}

Block block_of(std::span<const trend::MapTile> tiles, trend::Genre genre, std::size_t max_words) {
    constexpr double kHeaderShare = 0.2; // 見出しに使う広さ。話題の合計に対する割合
    Block block{.genre = genre, .tiles = {}, .weight = 0};
    for (std::size_t index = 0; index < tiles.size(); ++index)
        if (tiles[index].genre == genre) block.tiles.push_back(index);
    std::ranges::stable_sort(block.tiles, [&](std::size_t left, std::size_t right) {
        const trend::MapTile& a = tiles[left];
        const trend::MapTile& b = tiles[right];
        return a.interest != b.interest ? a.interest > b.interest
                                        : a.row.item.rank < b.row.item.rank;
    });
    for (std::size_t at = 0; at < std::min(max_words, block.tiles.size()); ++at)
        block.weight += tile_weight(tiles[block.tiles[at]].interest);
    block.weight *= 1 + kHeaderShare;
    return block;
}

std::vector<Block> blocks_of(std::span<const trend::MapTile> tiles,
                             std::span<const trend::Genre> genres, std::size_t max_words) {
    constexpr double kFloorOfMedian = 0.35; // ジャンル名と話題 1 つが読める広さ
    std::vector<Block> blocks;
    std::vector<double> weights;
    for (const trend::Genre genre : genres) {
        Block block = block_of(tiles, genre, max_words);
        if (block.tiles.empty()) continue;
        weights.push_back(block.weight);
        blocks.push_back(std::move(block));
    }
    if (blocks.size() < 2) return blocks;
    const double floor = median(std::move(weights)) * kFloorOfMedian;
    for (Block& block : blocks) block.weight = std::max(block.weight, floor);
    return blocks;
}

// 重みの合計に広さの物差しを掛け、幅で割る。幅の 1.2 倍 (横長の画面では 640px) から 6 倍まで
double map_height(double width, double total_weight) {
    constexpr double kUnitArea = 10'000; // 興味が最大の話題 1 つの広さ
    constexpr double kMinRatio = 1.2;
    constexpr double kMinOnWideScreen = 640;
    constexpr double kMaxRatio = 6;
    const double least = std::min(width * kMinRatio, kMinOnWideScreen);
    return std::round(
        std::min(width * kMaxRatio, std::max(least, total_weight * kUnitArea / width)));
}

PlacedBlock place_words(const Block& block, const Rect& cell, std::span<const trend::MapTile> tiles,
                        std::size_t max_words) {
    const Rect frame = inset(cell, kBlockGap);
    const Rect inside{.x = 0,
                      .y = kHeaderHeight,
                      .width = frame.width,
                      .height = std::max(0.0, frame.height - kHeaderHeight)};
    const auto by_area =
        static_cast<std::size_t>(std::floor(inside.width * inside.height / kMinWordArea));
    std::vector<double> weights;
    for (const std::size_t tile : block.tiles) weights.push_back(tile_weight(tiles[tile].interest));
    const std::vector<Cell> cells = squarify_readable(
        weights, inside, std::clamp<std::size_t>(by_area, 1, max_words), kMinWord);

    PlacedBlock placed{.genre = block.genre,
                       .rect = frame,
                       .words = {},
                       .hidden_count = block.tiles.size() - cells.size()};
    for (const Cell& word : cells)
        placed.words.push_back(
            {.tile = block.tiles[word.index], .rect = inset(word.rect, kWordGap)});
    return placed;
}

} // namespace

double tile_weight(double interest) {
    constexpr double kFloor = 0.03;
    constexpr double kSharpness = 4; // 上位の興味は 0.7〜1 に固まるので、差を広げる
    return kFloor + std::pow(std::clamp(interest, 0.0, 1.0), kSharpness);
}

MapLayout lay_out_map(std::span<const trend::MapTile> tiles, std::span<const trend::Genre> genres,
                      double width) {
    const std::size_t max_words = genres.size() == 1 ? kWordsInSingleBlock : kWordsPerBlock;
    const std::vector<Block> blocks = blocks_of(tiles, genres, max_words);
    std::vector<double> weights;
    double total = 0;
    for (const Block& block : blocks) {
        weights.push_back(block.weight);
        total += block.weight;
    }
    MapLayout layout{.height = map_height(width, total), .blocks = {}};
    const Rect frame{.x = 0, .y = 0, .width = width, .height = layout.height};
    for (const Cell& cell : squarify(weights, frame))
        layout.blocks.push_back(place_words(blocks[cell.index], cell.rect, tiles, max_words));
    return layout;
}

WordLook word_look(const Rect& rect, double interest) {
    constexpr double kHotInterest = 0.8;
    constexpr double kLineHeight = 1.3;
    constexpr double kPadding = 6;
    constexpr double kLarge = 24'000;
    constexpr double kMiddle = 12'000;
    constexpr double kSmall = 6'000;
    const double area = rect.width * rect.height;
    const double level = std::clamp(interest, 0.0, 1.0);
    WordLook look;
    look.font_size = area >= kLarge ? 17 : area >= kMiddle ? 15 : area >= kSmall ? 13 : 12;
    look.lines = std::max(
        1, static_cast<int>(std::floor((rect.height - kPadding) / (look.font_size * kLineHeight))));
    look.is_hot = level >= kHotInterest;
    look.lightness = static_cast<int>(std::round(
        look.is_hot ? 44 - 12 * (level - kHotInterest) / (1 - kHotInterest) : 92 - 14 * level));
    return look;
}

} // namespace tendentia::screens
