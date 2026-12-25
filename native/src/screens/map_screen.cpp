// Domain: trend-crawler
#include "screens/map_screen.h"

#include "screens/look.h"
#include "screens/map_layout.h"
#include "trend/interest_shape.h"

#include <portus/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::screens {
namespace {

using portus::Json;
using portus::markup::html;
using portus::markup::Html;
using portus::markup::Link;
using portus::markup::selected;

struct WeightStepView {
    std::string_view value;
    double weight;
    std::string_view label;
};
constexpr std::array<WeightStepView, 5> kWeightSteps{{
    {.value = "0", .weight = 0, .label = "ほぼ興味なし"},
    {.value = "0.5", .weight = 0.5, .label = "少し"},
    {.value = "1", .weight = 1, .label = "ふつう"},
    {.value = "2", .weight = 2, .label = "興味あり"},
    {.value = "3", .weight = 3, .label = "とても興味あり"},
}};

Html preset_tab(const MapPresets& presets, std::size_t index, bool is_renaming) {
    const std::string& name = presets.maps[index].name;
    const auto number = static_cast<std::int64_t>(index);
    if (index != presets.active) {
        return html(
            R"(<span class="tm-map-tab">)"
            R"(<button type="button" class="tm-map-open" data-do="open" data-value="{}">{}</button>)"
            R"(</span>)",
            number, name);
    }
    if (is_renaming) {
        return html(
            R"(<span class="tm-map-tab active">)"
            R"(<input id="mapName" type="text" maxlength="{}" value="{}" aria-label="マップの名前">)"
            R"(<button type="button" class="ghost" data-rename-save>決定</button></span>)",
            kMaxPresetName, name);
    }
    Html remove;
    if (presets.maps.size() > 1) {
        remove =
            html(R"(<button type="button" class="tm-map-icon" data-do="remove" data-value="{}" )"
                 R"(title="このマップを消す" aria-label="このマップを消す">×</button>)",
                 number);
    }
    return html(
        R"(<span class="tm-map-tab active">)"
        R"(<button type="button" class="tm-map-open" data-do="open" data-value="{}">{}</button>)"
        R"(<button type="button" class="tm-map-icon" data-rename title="名前を変える" )"
        R"(aria-label="名前を変える">✎</button>{}</span>)",
        number, name, remove);
}

Html preset_tabs(const MapPresets& presets, bool is_renaming) {
    Html tabs;
    for (std::size_t index = 0; index < presets.maps.size(); ++index)
        tabs += preset_tab(presets, index, is_renaming);
    if (presets.maps.size() < kMaxPresets) {
        tabs += html(R"(<button type="button" class="tm-map-add ghost" data-do="add" )"
                     R"h(title="マップを足す ({} つまで)">＋ マップ</button>)h",
                     kMaxPresets);
    }
    return html(R"(<div class="tm-maps" role="tablist" aria-label="保存したマップ">{}</div>)",
                tabs);
}

Html weight_select(const trend::MapGenre& genre) {
    Html options;
    for (const WeightStepView& step : kWeightSteps) {
        options += html(R"(<option value="{}" {}>{}</option>)", step.value,
                        selected(step.weight == genre.weight), step.label);
    }
    return html(R"(<select class="tm-weight" data-weight="{}" aria-label="{} の興味">{}</select>)",
                trend::genre_id(genre.genre), trend::genre_label(genre.genre), options);
}

Html genre_chips(const MapScreenView& view, const std::vector<trend::Genre>& chosen) {
    Html chips;
    for (const trend::MapGenre& genre : view.map.genres) {
        const bool is_chosen = std::ranges::contains(chosen, genre.genre);
        chips += html(
            R"(<div class="tm-legend-item"><button type="button" class="tm-chip{}" data-style="{}" )"
            R"(data-do="toggle" data-value="{}" aria-pressed="{}" title="押すたびに選ぶ / 外す">)"
            R"({} <span class="muted">{}</span></button>{}</div>)",
            is_chosen ? " active" : "", hue_style(genre.genre), trend::genre_id(genre.genre),
            is_chosen ? "true" : "false", trend::genre_label(genre.genre), genre.count,
            view.can_personalize ? weight_select(genre) : Html());
    }
    return html(
        R"(<div class="tm-legend">)"
        R"(<button type="button" class="tm-chip tm-chip-all" data-do="all">すべて</button>)"
        R"(<button type="button" class="tm-chip tm-chip-all" data-do="clear">クリア</button>)"
        R"({}</div>)",
        chips);
}

Html keyword_form(const trend::InterestPrefs& prefs) {
    std::string words;
    for (const std::string& keyword : prefs.keywords) {
        if (!words.empty()) words += "、";
        words += keyword;
    }
    return html(R"(<div class="tm-keywords" data-prefs="{}">)"
                R"(<label><span>気になる言葉 (読点・カンマ・改行で区切る)</span>)"
                R"(<input id="mapKeywords" type="text" maxlength="800" value="{}" )"
                R"(placeholder="例: AI、ゲーム、ラーメン"></label>)"
                R"(<button type="button" data-save-keywords>保存</button>)"
                R"(<span id="mapStatus" class="muted"></span></div>)",
                trend::to_json(prefs).dump(), words);
}

std::string box_style(const Rect& rect) {
    return std::format("left:{:.1f}px;top:{:.1f}px;width:{:.1f}px;height:{:.1f}px", rect.x, rect.y,
                       rect.width, rect.height);
}

// 開いた記録に送る中身
std::string click_text(const trend::MapTile& tile) {
    return Json::object({{"key", tile.row.key},
                         {"genre", trend::genre_id(tile.genre)},
                         {"sourceId", tile.source_id},
                         {"title", tile.row.item.title}})
        .dump();
}

Html word(const trend::MapTile& tile, const Rect& rect, bool is_recorded) {
    constexpr double kPercent = 100;
    const WordLook look = word_look(rect, tile.interest);
    const std::string hot = look.is_hot ? " tt-word-hot" : "";
    const std::string style =
        std::format("{};font-size:{}px;--tt-lines:{};--tm-l:{}%", box_style(rect), look.font_size,
                    look.lines, look.lightness);
    const std::string title =
        std::format("{}\n{} {}位 / 興味 {}%", tile.row.item.title, tile.source_name,
                    tile.row.item.rank, std::lround(tile.interest * kPercent));
    const std::string click = is_recorded ? click_text(tile) : std::string();
    if (!tile.row.item.url) {
        return html(R"(<div class="tt-word{}" data-style="{}" title="{}" data-click="{}">)"
                    R"(<span class="tt-word-title">{}</span></div>)",
                    hot, style, title, click, tile.row.item.title);
    }
    return html(
        R"(<a class="tt-word{}" data-style="{}" title="{}" data-click="{}" href="{}" )"
        R"(target="_blank" rel="noopener noreferrer"><span class="tt-word-title">{}</span></a>)",
        hot, style, title, click, Link(*tile.row.item.url), tile.row.item.title);
}

Html block(const MapScreenView& view, const PlacedBlock& placed) {
    constexpr double kNarrow = 140; // これより細いと、件数を縮めてジャンル名を潰さない
    Html more;
    if (placed.hidden_count > 0) {
        more = html(R"(<span class="tt-more">{}</span>)",
                    placed.rect.width < kNarrow ? std::format("+{}", placed.hidden_count)
                                                : std::format("ほか {} 件 ›", placed.hidden_count));
    }
    Html words;
    for (const PlacedWord& each : placed.words)
        words += word(view.map.tiles[each.tile], each.rect, view.can_personalize);
    return html(R"(<section class="tt-block" data-style="{};{}">)"
                R"(<button type="button" class="tt-block-head" data-do="focus" data-value="{}" )"
                R"(title="このジャンルだけ表示"><span>{}</span>{}</button>{}</section>)",
                box_style(placed.rect), hue_style(placed.genre), trend::genre_id(placed.genre),
                trend::genre_label(placed.genre), more, words);
}

Html treemap(const MapScreenView& view, const std::vector<trend::Genre>& genres) {
    if (view.map.tiles.empty()) {
        return empty_notice(
            "まだトレンドがありません。「今すぐ巡回」を押すか、次の自動巡回を待ってください。");
    }
    const MapLayout layout = lay_out_map(view.map.tiles, genres, view.width);
    if (layout.blocks.empty()) {
        return empty_notice(
            "ジャンルが選ばれていません。上のジャンルを押すか「すべて」を押してください。");
    }
    Html blocks;
    for (const PlacedBlock& placed : layout.blocks) blocks += block(view, placed);
    return html(R"(<div class="tt-treemap" data-style="height:{}px">{}</div>)",
                std::lround(layout.height), blocks);
}

} // namespace

Html map_screen(const MapScreenView& view) {
    const std::vector<trend::Genre> chosen =
        selected_genres(view.presets.maps.at(view.presets.active));
    std::vector<trend::Genre> shown; // マップにあるジャンルを、画面の順に
    for (const trend::MapGenre& genre : view.map.genres)
        if (std::ranges::contains(chosen, genre.genre)) shown.push_back(genre.genre);
    return html(
        R"(<div class="tm-view foundation-form">{}<p class="tm-help muted">)"
        R"(色はジャンル、広さは興味の度合いです。ジャンルは押すたびに選ぶ / 外すを切り替え、)"
        R"(いくつでも組み合わせられます。選び方はマップごとにこのブラウザへ保存されます。</p>{}{}{}</div>)",
        preset_tabs(view.presets, view.is_renaming), genre_chips(view, chosen),
        view.can_personalize ? keyword_form(view.map.prefs) : Html(), treemap(view, shown));
}

} // namespace tendentia::screens
