// Domain: trend-crawler
#include "screens/tendency_screen.h"

#include "screens/look.h"
#include "trend/types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace tendentia::screens {
namespace {

using portus::markup::html;
using portus::markup::Html;

constexpr double kPercent = 100;

// 記録には、今は無いジャンルも残っている
std::string hue_of(const std::string& genre_id) {
    const std::optional<trend::Genre> genre = trend::genre_from_id(genre_id);
    return genre ? hue_style(*genre) : "--tm-h:220";
}

std::string label_of(const std::string& genre_id) {
    const std::optional<trend::Genre> genre = trend::genre_from_id(genre_id);
    return genre ? std::string(trend::genre_label(*genre)) : genre_id;
}

Html genre_bars(const trend_store::Tendency& tendency) {
    constexpr std::size_t kMaxBars = 8;
    constexpr std::int64_t kMinWidth = 4;
    Html rows;
    for (std::size_t at = 0; at < std::min(kMaxBars, tendency.genres.size()); ++at) {
        const trend_store::GenreShare& genre = tendency.genres[at];
        const std::int64_t share = std::llround(genre.share * kPercent);
        rows += html(R"(<li><span class="tt-label">{}</span><span class="tt-bar">)"
                     R"(<span data-style="{};width:{}%"></span></span>)"
                     R"(<span class="tt-value muted">{}% ({} 回)</span></li>)",
                     label_of(genre.genre), hue_of(genre.genre), std::max(kMinWidth, share), share,
                     genre.count);
    }
    return html(R"(<ul class="tt-genres">{}</ul>)", rows);
}

Html weekly_bars(const trend_store::Tendency& tendency) {
    constexpr std::size_t kYearLength = 5; // "2026-"
    std::int64_t most = 1;
    for (const trend_store::WeeklyClicks& week : tendency.weekly) most = std::max(most, week.total);
    Html bars;
    for (const trend_store::WeeklyClicks& week : tendency.weekly) {
        const double ratio = static_cast<double>(week.total) / static_cast<double>(most);
        bars += html(R"(<div class="tt-week" title="{} の週: {} 回">)"
                     R"(<span class="tt-week-bar" data-style="height:{}%"></span>)"
                     R"(<span class="tt-week-label muted">{}</span></div>)",
                     week.week_start, week.total, std::llround(ratio * kPercent),
                     week.week_start.substr(kYearLength));
    }
    return html(R"(<div class="tt-weekly" aria-label="週ごとに開いた回数">{}</div>)", bars);
}

Html topic_list(const trend_store::Tendency& tendency) {
    if (tendency.topics.empty()) return {};
    Html rows;
    for (const trend_store::OpenedTopic& topic : tendency.topics) {
        rows += html(R"(<li><span class="tt-dot" data-style="{}"></span>{} )"
                     R"(<span class="muted">{} 回</span></li>)",
                     hue_of(topic.genre), topic.title, topic.count);
    }
    return html(R"(<ol class="tt-topics">{}</ol>)", rows);
}

} // namespace

Html tendency_screen(const trend_store::Tendency& tendency) {
    const Html body =
        tendency.total == 0
            ? html(R"(<p class="muted">{}</p>)",
                   "まだ記録がありません。マップから記事を開くと、あなたの好みを学んで大きさが変わ"
                   "ります。")
            : html(R"(<div class="tt-grid"><section><h3>よく見るジャンル</h3>{}</section>)"
                   R"(<section><h3>週ごとに開いた回数</h3>{}</section>)"
                   R"(<section><h3>よく開いた話題</h3>{}</section></div>)",
                   genre_bars(tendency), weekly_bars(tendency), topic_list(tendency));
    return html(
        R"(<details class="tt-view" open><summary>あなたの傾向 )"
        R"(<span class="muted">(直近 90 日に開いた {} 件から)</span></summary>{}</details>)",
        tendency.total, body);
}

} // namespace tendentia::screens
