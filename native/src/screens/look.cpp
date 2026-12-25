// Domain: trend-crawler
#include "screens/look.h"

#include "support/utc_time.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <format>
#include <utility>

namespace tendentia::screens {
namespace {

using portus::markup::html;
using portus::markup::Html;
using portus::markup::Link;

// trend::all_genres() と同じ順
constexpr std::array<int, trend::kGenreCount> kGenreHues{216, 302, 0,   140, 192, 262, 176, 248,
                                                         28,  12,  330, 82,  50,  345, 318, 288,
                                                         200, 38,  96,  20,  64,  125, 160, 272};

} // namespace

int genre_hue(trend::Genre genre) { return kGenreHues.at(std::to_underlying(genre)); }

std::string hue_style(trend::Genre genre) { return "--tm-h:" + std::to_string(genre_hue(genre)); }

std::string_view kind_label(trend::SourceKind kind) {
    switch (kind) {
        using enum trend::SourceKind;
        case Rss: return "RSS / Atom";
        case AppleTop: return "Apple ランキング";
        case WikipediaTop: return "Wikipedia 閲覧数";
        case AnilistAnime: return "AniList アニメ";
        case AnilistManga: return "AniList マンガ";
        case HackerNewsTop: return "Hacker News";
        case NarouRanking: return "小説家になろう API";
    }
    return "";
}

std::string time_text(std::string_view iso) {
    constexpr std::chrono::hours kJapanOffset{9};
    const std::optional<support::UtcTime> time = support::time_from_iso(iso);
    if (!time) return std::string(iso);
    const support::UtcTime local = *time + kJapanOffset;
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date(day);
    const std::chrono::hh_mm_ss clock(local - day);
    return std::format("{}/{} {:02}:{:02}", static_cast<unsigned>(date.month()),
                       static_cast<unsigned>(date.day()), clock.hours().count(),
                       clock.minutes().count());
}

Html empty_notice(std::string_view text) { return html(R"(<div class="empty">{}</div>)", text); }

Html title_link(std::string_view title, const std::optional<std::string>& url) {
    if (!url) return html("{}", title);
    return html(R"(<a href="{}" target="_blank" rel="noopener noreferrer">{}</a>)", Link(*url),
                title);
}

} // namespace tendentia::screens
