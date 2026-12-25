// Domain: trend-analysis
#include "audience/public_stats.h"

namespace tendentia::audience {
namespace {

using enum AgeBand;

// 5 歳ごとの値。10〜14 歳から 75〜79 歳まで
constexpr std::size_t kFiveYearCount = 14;
using ByFiveYears = std::array<double, kFiveYearCount>;

// 人口推計 2026 年 7 月 1 日 (確定値、総人口、千人)
constexpr ByFiveYears kPeople{5'081, 5'526, 6'237, 6'563, 6'403, 6'609, 7'390,
                              8'207, 9'703, 8'973, 7'719, 7'164, 7'493, 8'777};
// 10〜14 歳のうち、13 歳と 14 歳の分
constexpr double kFrom13 = 2.0 / 5;

constexpr double people_counted(std::size_t five_years) {
    return kPeople.at(five_years) * 1'000 * (five_years == 0 ? kFrom13 : 1);
}

constexpr ByAge<double> kPopulation = [] {
    ByAge<double> all{};
    for (std::size_t i = 0; i < kFiveYearCount; ++i) all.at(i / 2) += people_counted(i);
    return all;
}();

// 5 歳ごとの割合 (%) を、人口で重みを付けて 10 歳ごとにする
constexpr ByAge<double> by_age(const ByFiveYears& percents) {
    ByAge<double> rates{};
    for (std::size_t i = 0; i < kFiveYearCount; ++i)
        rates.at(i / 2) += percents.at(i) / 100 * people_counted(i) / kPopulation.at(i / 2);
    return rates;
}

// 令和 3 年社会生活基本調査 表 30-2-2 (男女総数、過去 1 年間にした人の割合)
constexpr ByAge<double> kGameRates =
    by_age({79.7, 74.1, 71.8, 68.3, 65.8, 62.3, 59.6, 53.8, 42.6, 36.6, 26.3, 18.8, 12.5, 8.7});
constexpr ByAge<double> kMangaRates =
    by_age({70.2, 62.0, 60.6, 62.3, 62.4, 60.7, 55.5, 47.3, 39.0, 27.9, 19.2, 11.0, 6.1, 4.3});
constexpr ByAge<double> kReadingRates =
    by_age({42.6, 35.5, 33.5, 32.7, 32.4, 31.9, 33.2, 34.2, 34.2, 34.3, 32.9, 31.4, 28.3, 24.7});
constexpr ByAge<double> kMusicRates =
    by_age({67.4, 78.9, 81.4, 76.7, 73.7, 72.4, 68.3, 64.9, 62.2, 56.2, 46.5, 34.9, 24.3, 16.5});

// 情報通信メディアの利用時間と情報行動に関する調査 令和 7 年度
constexpr Rate usage(double percent, double margin) {
    return {.value = percent / 100, .margin = margin / 100};
}
constexpr ByAge<Rate> kXUsage{usage(56.4, 8.2), usage(73.4, 5.9), usage(67.7, 6.0),
                              usage(57.0, 5.6), usage(40.2, 5.2), usage(24.8, 5.1),
                              usage(10.8, 3.5)};

constexpr std::array<PublicationView, 3> kPublications{{
    {.name = "総務省 人口推計", .edition = "2026 年 7 月 1 日 (確定値)"},
    {.name = "総務省 情報通信メディアの利用時間と情報行動に関する調査", .edition = "令和 7 年度"},
    {.name = "総務省 社会生活基本調査", .edition = "令和 3 年"},
}};

} // namespace

const ByAge<AgeBand>& all_age_bands() {
    static constexpr ByAge<AgeBand> kAll{Teens,   Twenties, Thirties, Forties,
                                         Fifties, Sixties,  Seventies};
    return kAll;
}

std::string_view age_band_label(AgeBand band) {
    switch (band) {
        case Teens: return "10代 (13 歳から)";
        case Twenties: return "20代";
        case Thirties: return "30代";
        case Forties: return "40代";
        case Fifties: return "50代";
        case Sixties: return "60代";
        case Seventies: return "70代";
    }
    return "";
}

const ByAge<double>& population() { return kPopulation; }
const ByAge<Rate>& x_usage() { return kXUsage; }

std::optional<Hobby> hobby_of(trend::Genre genre) {
    switch (genre) {
        case trend::Genre::Game: return Hobby::Game;
        case trend::Genre::Manga: return Hobby::Manga;
        case trend::Genre::Novel:
        case trend::Genre::Book: return Hobby::Reading;
        case trend::Genre::Music: return Hobby::Music;
        default: return std::nullopt;
    }
}

std::string_view hobby_label(Hobby hobby) {
    switch (hobby) {
        case Hobby::Game: return "ゲームをする人";
        case Hobby::Manga: return "マンガを読む人";
        case Hobby::Reading: return "趣味で本を読む人";
        case Hobby::Music: return "音楽を聴く人";
    }
    return "";
}

const ByAge<double>& hobby_rates(Hobby hobby) {
    switch (hobby) {
        case Hobby::Game: return kGameRates;
        case Hobby::Manga: return kMangaRates;
        case Hobby::Reading: return kReadingRates;
        case Hobby::Music: break;
    }
    return kMusicRates;
}

std::span<const PublicationView> publications() { return kPublications; }

} // namespace tendentia::audience
