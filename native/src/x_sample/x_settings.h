// Domain: trend-analysis
#pragma once
// X から取る量と、月の上限額。はじめは「切」で、上限額は空。上限額が空なら取りに行かない
#include "support/expected.h"

#include <portus/json.hpp>

#include <cstdint>
#include <optional>

namespace tendentia::x_sample {

using MicroDollars = std::int64_t; // 100 万分の 1 ドル

// X の公式の料金 (2026 年 12 月)
inline constexpr MicroDollars kPostPrice = 5'000;     // 投稿 1 件
inline constexpr MicroDollars kProfilePrice = 10'000; // 利用者 1 人
inline constexpr MicroDollars kCountPrice = 5'000;    // 件数の 1 回
inline constexpr MicroDollars kOneDollar = 1'000'000;

struct XSettings {
    bool is_enabled = false;
    std::optional<int> monthly_cap_dollars;
    int topics_per_day = 2;    // 標本を取る話題
    int posts_per_topic = 100; // 1 話題の、1 日の標本
    int usual_per_week = 500;  // ふだんの標本
    int counted_topics = 40;   // 件数を見る話題。1 日 1 回

    bool operator==(const XSettings&) const = default;
};

// 直すところがあれば、日本語で返す
[[nodiscard]] support::Expected<XSettings> read_x_settings(const portus::Json& written);
[[nodiscard]] portus::Json to_json(const XSettings& settings);
// 全部を取ったときの、30 日の費用
[[nodiscard]] MicroDollars monthly_cost(const XSettings& settings);

} // namespace tendentia::x_sample
