// Domain: trend-analysis
#pragma once
// 推定の土台にする公的な統計。数字はここだけに置き、新しい版が出たら書き換える
#include "trend/types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace tendentia::audience {

// 総務省の X の利用率の調査に合わせた区分。13 歳未満と 80 歳以上は調査に無いので、推定もしない
enum class AgeBand : std::uint8_t {
    Teens,
    Twenties,
    Thirties,
    Forties,
    Fifties,
    Sixties,
    Seventies
};
inline constexpr std::size_t kAgeBandCount = 7;
template <typename T>
using ByAge = std::array<T, kAgeBandCount>;

[[nodiscard]] const ByAge<AgeBand>& all_age_bands();
[[nodiscard]] std::string_view age_band_label(AgeBand band);

struct Rate {
    double value = 0;
    double margin = 0; // 標本の誤差 (95%)
};

[[nodiscard]] const ByAge<double>& population(); // 人
[[nodiscard]] const ByAge<Rate>& x_usage();      // X を使っている割合

// 分野に当たる趣味。当たるものが調査に無い分野は多い
enum class Hobby : std::uint8_t { Game, Manga, Reading, Music };
[[nodiscard]] std::optional<Hobby> hobby_of(trend::Genre genre);
[[nodiscard]] std::string_view hobby_label(Hobby hobby); // "ゲームをする人"
// 過去 1 年間にした人の割合
[[nodiscard]] const ByAge<double>& hobby_rates(Hobby hobby);
// 調査から時間がたっている分の幅 (90%)。前の調査からの 5 年で、ゲームの割合は 2 割動いた
inline constexpr double kHobbyDrift = 0.2;

struct PublicationView {
    std::string_view name;
    std::string_view edition;
};
[[nodiscard]] std::span<const PublicationView> publications();

} // namespace tendentia::audience
