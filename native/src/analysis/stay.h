// Domain: trend-analysis
#pragma once
// 「まだ一覧に残っているか」の予測。似た話題が過去にどれだけ残ったかを数え、その割合をそのまま使う
//   似ているか = 今の動き × ジャンルの組 × 出てからの日数。件数が足りなければ、区分を粗くする
#include "support/expected.h"
#include "trend/types.h"

#include <array>
#include <compare>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace tendentia::analysis {

inline constexpr std::array<int, 3> kHorizonDays{1, 3, 7};

enum class Momentum : std::uint8_t { Unknown, New, Up, Same, Down }; // 前の日と比べた動き
enum class GenreGroup : std::uint8_t { News, Tech, Works, People, Living };
enum class Age : std::uint8_t { Unknown, FirstDay, Days1To2, Days3To6, Days7Up };

[[nodiscard]] std::string_view momentum_id(Momentum momentum);
[[nodiscard]] Momentum momentum_from_id(std::string_view id); // 知らない id は Unknown
[[nodiscard]] std::string_view momentum_label(Momentum momentum);
[[nodiscard]] GenreGroup group_of(trend::Genre genre);
[[nodiscard]] std::string_view group_label(GenreGroup group);
// is_start_known = 初めて出た日が、記録の始まりより後だと分かっている
[[nodiscard]] Age age_of(std::int64_t days, bool is_start_known);
[[nodiscard]] std::string_view age_label(Age age);

struct Segment {
    Momentum momentum = Momentum::Unknown;
    GenreGroup group = GenreGroup::News;
    Age age = Age::Unknown;
    auto operator<=>(const Segment&) const = default;
};

struct StayCount {
    std::int64_t stayed = 0;
    std::int64_t total = 0;
};

struct StayForecast {
    double probability = 0;
    double low = 0; // 90% の区間 (Wilson)
    double high = 0;
    double overall = 0; // 全部の話題で残った割合。式が役に立つかを比べる相手
    std::int64_t sample_count = 0;
    std::string basis; // 使った区分。画面に出す
};

inline constexpr std::int64_t kMinStaySamples = 30;

class StayHistory {
public:
    void add(const Segment& segment, int horizon_days, const StayCount& count);
    // 似た話題が足りなければ失敗。何が足りないかを書く
    [[nodiscard]] support::Expected<StayForecast> forecast(const Segment& segment,
                                                           int horizon_days) const;

private:
    std::map<int, std::map<Segment, StayCount>> counts_;
};

} // namespace tendentia::analysis
