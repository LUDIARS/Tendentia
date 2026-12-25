// Domain: trend-analysis
#pragma once
// 閲覧数や検索数の目安が、これからどう動くか。対数に、だんだん弱まる傾きを当てはめる
//   log y(t+h) = log y(t) + 傾き·(φ + φ² + … + φʰ)、φ = 0.8。傾きは 2 点の傾きの中央値
//   (Theil-Sen)。幅は、同じ取得元で過去に外れた大きさの 5〜95%
#include "support/expected.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace tendentia::analysis {

struct DayAmount {
    std::int64_t day = 0; // 日の番号 (1 日で 1 進む)
    double amount = 0;    // 0 より大きい
};

struct AmountForecast {
    double amount = 0;
    double low = 0;
    double high = 0;
    double last = 0; // 今の値。「今のまま」と比べるのに使う
    std::int64_t sample_count = 0;
};

enum class Direction : std::uint8_t { Rising, Peak, Flat, Falling };

inline constexpr std::int64_t kMinAmountSamples = 30;

// history は日の順で、最後が今日。直近 14 日に 3 日分が無ければ nullopt
[[nodiscard]] std::optional<double> expected_log_change(std::span<const DayAmount> history,
                                                        int horizon_days);
[[nodiscard]] Direction direction_of(std::span<const DayAmount> history, double log_change);

// 1 つの取得元の、過去の外れ方。どの話題のどの日から予測しても、どれだけ外れたかを集める
class AmountErrors {
public:
    // 話題ごとの並び。どれも日の順
    explicit AmountErrors(std::span<const std::vector<DayAmount>> all_series);
    [[nodiscard]] support::Expected<AmountForecast> forecast(std::span<const DayAmount> history,
                                                             int horizon_days) const;

private:
    void add_series(std::span<const DayAmount> series);

    // 何日後か → log(実際) - log(予測)。小さい順
    std::map<int, std::vector<double>> errors_;
};

} // namespace tendentia::analysis
