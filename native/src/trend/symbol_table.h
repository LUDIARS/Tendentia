// Domain: trend-crawler
#pragma once
// Unicode の記号 (P = 句読点など、S = 数学の記号や絵文字など) の範囲
#include <span>

namespace tendentia::trend {

struct CodePointRange {
    char32_t first = 0;
    char32_t last = 0;
};

// 小さい順。隣り合う範囲はまとめてある
[[nodiscard]] std::span<const CodePointRange> symbol_ranges();

} // namespace tendentia::trend
