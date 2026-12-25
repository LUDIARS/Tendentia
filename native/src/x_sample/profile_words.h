// Domain: trend-analysis
#pragma once
// プロフィールに本人が書いた年代と立場を読む。推し量らない。書いていなければ「無い」
//   読んだ結果は、その場で件数に足すだけで、だれのものかは残さない (tally.h)
#include "audience/public_stats.h"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace tendentia::x_sample {

enum class Group : std::uint8_t { Student, Worker, Homemaker, Creator, Gamer };
inline constexpr std::size_t kGroupCount = 5;
[[nodiscard]] const std::array<Group, kGroupCount>& all_groups();
[[nodiscard]] std::string_view group_label(Group group); // "学生"

struct Declared {
    std::optional<audience::AgeBand> age; // 違う年代が 2 つ書いてあれば、分からないので無い
    std::bitset<kGroupCount> groups;
};
// year は、生まれ年から年齢を出すための今の年
[[nodiscard]] Declared read_profile(std::string_view profile, int year);

} // namespace tendentia::x_sample
