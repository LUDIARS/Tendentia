// Domain: trend-crawler
#include "screens/list_screen.h"

#include "screens/look.h"
#include "support/utc_time.h"

#include <portus/markup.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace tendentia::screens {
namespace {

using portus::markup::html;
using portus::markup::Html;

constexpr std::size_t kVisibleItems = 10; // 残りは「残り n 件を表示」で出す

Html movement_badge(const trend::Movement& movement) {
    const std::int64_t steps = std::abs(movement.delta.value_or(0));
    switch (movement.status) {
        using enum trend::MovementStatus;
        case New:
            return html(
                R"(<span class="tc-move tc-move-new" title="前回の巡回には無かった">{}</span>)",
                "NEW");
        case Up:
            return html(
                R"(<span class="tc-move tc-move-up" title="前回から {} 位上がった">↑{}</span>)",
                steps, steps);
        case Down:
            return html(
                R"(<span class="tc-move tc-move-down" title="前回から {} 位下がった">↓{}</span>)",
                steps, steps);
        case Same:
            return html(R"(<span class="tc-move tc-move-same" title="前回と同じ順位">{}</span>)",
                        "→");
        case Unknown: return {};
    }
    return {};
}

// 取得の前の 24 時間に、初めて見えたか
bool is_fresh(const trend::ItemRow& row, const std::optional<std::string>& fetched_at) {
    if (!row.first_seen_at || !fetched_at || row.movement.status == trend::MovementStatus::Unknown)
        return false;
    const auto fetched = support::time_from_iso(*fetched_at);
    const auto seen = support::time_from_iso(*row.first_seen_at);
    return fetched && seen && *fetched - *seen < std::chrono::hours(24);
}

Html item_row(const trend::ItemRow& row, const trend::SourceRanking& source, bool is_hidden) {
    const Html subtitle = row.item.subtitle && !row.item.subtitle->empty()
                              ? html(R"(<span class="tc-item-sub">{}</span>)", *row.item.subtitle)
                              : Html();
    const Html metric = row.item.metric && !row.item.metric->empty()
                            ? html(R"(<span class="tc-metric">{}</span>)", *row.item.metric)
                            : Html();
    return html(
        R"(<li class="tc-item{}{}" title="{}"><span class="tc-rank">{}</span>)"
        R"(<span class="tc-item-body"><span class="tc-item-title">{}</span>{}</span>{}{}</li>)",
        is_fresh(row, source.fetched_at) ? " tc-item-fresh" : "", is_hidden ? " hidden" : "",
        row.first_seen_at ? "初登場 " + time_text(*row.first_seen_at) : std::string(),
        row.item.rank, title_link(row.item.title, row.item.url), subtitle, metric,
        movement_badge(row.movement));
}

Html items_of(const trend::SourceRanking& source) {
    if (source.items.empty()) return empty_notice("まだ取得していません");
    Html rows;
    std::size_t count = 0;
    for (const trend::ItemRow& row : source.items)
        rows += item_row(row, source, count++ >= kVisibleItems);
    Html more;
    if (count > kVisibleItems) {
        more = html(
            R"(<button type="button" class="ghost tc-more" data-more>残り {} 件を表示</button>)",
            count - kVisibleItems);
    }
    return html(R"(<ol class="tc-items">{}</ol>{})", rows, more);
}

Html source_card(const trend::SourceRanking& ranking, bool can_edit) {
    const trend::Source& source = ranking.source;
    const Html refresh = can_edit ? html(R"(<button type="button" class="ghost" data-refresh="{}" )"
                                         R"(title="このソースだけ取り直す">↻</button>)",
                                         source.id)
                                  : Html();
    const Html error = ranking.error ? html(R"(<div class="tc-error">⚠ 最新の巡回に失敗: {}</div>)",
                                            *ranking.error)
                                     : Html();
    return html(R"(<article class="tc-source"><header class="tc-source-head"><div><h4>{}</h4>)"
                R"(<p class="tc-source-meta">{}{}</p></div>{}</header>{}{}</article>)",
                source.name, kind_label(source.kind),
                ranking.fetched_at ? " · 取得 " + time_text(*ranking.fetched_at) : std::string(),
                refresh, error, items_of(ranking));
}

Html reason_mark(trend::HighlightReason reason) {
    switch (reason) {
        using enum trend::HighlightReason;
        case Cross:
            return html(R"(<span class="tc-reason tc-reason-cross">{}</span>)", "複数サイト");
        case New: return html(R"(<span class="tc-reason tc-reason-new">{}</span>)", "新登場");
        case Up: return html(R"(<span class="tc-reason tc-reason-up">{}</span>)", "急上昇");
    }
    return {};
}

Html highlights_of(const trend::GenreRanking& genre) {
    if (genre.highlights.empty()) return {};
    Html rows;
    for (const trend::Highlight& highlight : genre.highlights) {
        Html reasons;
        for (const trend::HighlightReason reason : highlight.reasons)
            reasons += reason_mark(reason);
        rows += html(R"(<li>{}<span class="tc-highlight-title">{}</span>)"
                     R"(<span class="muted">{} {}位</span></li>)",
                     reasons, title_link(highlight.title, highlight.url), highlight.source_name,
                     highlight.rank);
    }
    return html(R"(<ul class="tc-highlights">{}</ul>)", rows);
}

Html genre_section(const trend::GenreRanking& genre, bool can_edit) {
    Html cards;
    for (const trend::SourceRanking& source : genre.sources) cards += source_card(source, can_edit);
    return html(
        R"(<section class="tc-genre"><h3>{}</h3>{}<div class="tc-source-grid">{}</div></section>)",
        trend::genre_label(genre.genre), highlights_of(genre), cards);
}

Html cross_hits(const std::vector<trend::CrossHit>& hits) {
    if (hits.empty()) return {};
    Html rows;
    for (const trend::CrossHit& hit : hits) {
        std::string sources;
        for (const trend::CrossHitSource& source : hit.sources) {
            if (!sources.empty()) sources += " · ";
            sources += source.name + " " + std::to_string(source.rank) + "位";
        }
        rows += html(R"(<li><span class="tc-cross-title">{}</span>)"
                     R"(<span class="tc-cross-sources">{}</span></li>)",
                     hit.title, sources);
    }
    return html(R"(<section class="tc-cross"><h3>複数のソースで話題</h3>)"
                R"(<ul class="tc-cross-list">{}</ul></section>)",
                rows);
}

Html genre_tab(std::string_view id, std::string_view label, bool is_active) {
    return html(R"(<button type="button" class="wl-subtab{}" data-list-genre="{}">{}</button>)",
                is_active ? " active" : "", id, label);
}

} // namespace

Html list_screen(const ListScreenView& view) {
    if (view.overview.genres.empty())
        return empty_notice("有効なソースがありません。下の設定でソースを有効にしてください。");
    const bool is_known = view.genre && std::ranges::contains(view.overview.genres, *view.genre,
                                                              &trend::GenreRanking::genre);
    Html tabs = genre_tab("", "すべて", !is_known);
    Html sections;
    for (const trend::GenreRanking& genre : view.overview.genres) {
        const bool is_active = is_known && genre.genre == *view.genre;
        tabs += genre_tab(trend::genre_id(genre.genre), trend::genre_label(genre.genre), is_active);
        if (!is_known || is_active) sections += genre_section(genre, view.can_edit);
    }
    const std::string crawled =
        view.overview.last_crawled_at
            ? "最終巡回 " + time_text(*view.overview.last_crawled_at)
            : "まだ巡回していません。「今すぐ巡回」を押すか、次の自動巡回を待ってください。";
    return html(R"(<p class="tc-crawled muted">{}</p><nav class="tc-genre-tabs">{}</nav>{}{})",
                crawled, tabs, is_known ? Html() : cross_hits(view.overview.cross_hits), sections);
}

} // namespace tendentia::screens
