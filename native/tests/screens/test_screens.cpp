// Domain: trend-crawler
#include "golden.h"
#include "screens/list_screen.h"
#include "screens/look.h"
#include "screens/map_layout.h"
#include "screens/map_presets.h"
#include "screens/map_screen.h"
#include "screens/outlook_screen.h"
#include "screens/page.h"
#include "screens/settings_screen.h"
#include "screens/tendency_screen.h"
#include "screens/treemap.h"
#include "testing.h"

#include <portus/json.hpp>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::screens;
using portus::Json;

const Json& golden() {
    static const Json written = testing::read_golden("screens/golden/map.json");
    return written;
}

trend::MapTile tile(const std::string& title, trend::Genre genre, double interest,
                    std::optional<std::string> url = std::nullopt) {
    trend::MapTile made;
    made.row.item = {.rank = 1,
                     .title = title,
                     .subtitle = std::nullopt,
                     .url = std::move(url),
                     .metric = std::nullopt};
    made.row.key = title;
    made.genre = genre;
    made.source_id = "s";
    made.source_name = "見本";
    made.interest = interest;
    return made;
}

trend::MapTile tile_from(const Json& written) {
    const Json& url = written.at("url");
    trend::MapTile made = tile(written.at("title").as_string(),
                               trend::genre_from_id(written.at("genre").as_string()).value(),
                               written.at("interest").as_number(),
                               url.is_string() ? std::optional(url.as_string()) : std::nullopt);
    made.row.item.rank = static_cast<std::int64_t>(written.at("rank").as_number());
    return made;
}

// begin と end に挟まれた文字列を、出てきた順に取り出す
std::vector<std::string> between(std::string_view text, std::string_view begin,
                                 std::string_view end) {
    std::vector<std::string> found;
    for (std::size_t at = text.find(begin); at != std::string_view::npos;
         at = text.find(begin, at)) {
        at += begin.size();
        found.emplace_back(text.substr(at, text.find(end, at) - at));
    }
    return found;
}

std::vector<std::string> texts(const Json& written) {
    std::vector<std::string> found;
    for (const Json& text : written.items()) found.push_back(text.as_string());
    return found;
}

std::string map_html(const trend::TrendMap& map, const MapPresets& presets = default_presets(),
                     bool can_personalize = true, bool is_renaming = false) {
    return map_screen({.map = map,
                       .presets = presets,
                       .width = 800,
                       .can_personalize = can_personalize,
                       .is_renaming = is_renaming})
        .str();
}

} // namespace

TENDENTIA_TEST("ツリーマップ: Node 版と同じ位置と大きさに、同じ話題を並べる") {
    TENDENTIA_CHECK(!golden().at("maps").items().empty());
    for (const Json& written : golden().at("maps").items()) {
        trend::TrendMap map;
        for (const trend::Genre genre : trend::all_genres())
            map.genres.push_back({.genre = genre, .weight = 1, .count = 1});
        for (const Json& each : written.at("tiles").items()) map.tiles.push_back(tile_from(each));
        MapPresets presets = default_presets();
        presets.maps[0].genres.emplace();
        for (const Json& id : written.at("chosen").items())
            presets.maps[0].genres->push_back(trend::genre_from_id(id.as_string()).value());
        const std::string html = map_screen({.map = map,
                                             .presets = presets,
                                             .width = written.at("width").as_number(),
                                             .can_personalize = false,
                                             .is_renaming = false})
                                     .str();
        const std::string treemap = html.substr(html.find("tt-treemap"));
        std::vector<std::string> styles = between(treemap, "data-style=\"", "\"");
        const Json& expected = written.at("expected");
        TENDENTIA_CHECK_TEXT(styles.front(), "height:" + expected.at("height").as_string());
        styles.erase(styles.begin());
        TENDENTIA_CHECK(styles == texts(expected.at("styles")));
        TENDENTIA_CHECK(between(treemap, "tt-more\">", "<") == texts(expected.at("more")));
    }
}

TENDENTIA_TEST(
    "ツリーマップ: 重みに比例した広さで枠を埋める。0 以下は置かず、細すぎるなら数を減らす") {
    const Rect frame{.x = 0, .y = 0, .width = 360, .height = 600};
    const std::vector<double> weights{6, 0, 6, 4, -1, 3, 2, 2, 1};
    const std::vector<Cell> cells = squarify(weights, frame);
    TENDENTIA_CHECK(cells.size() == 7);
    double area = 0;
    for (const Cell& cell : cells) {
        area += cell.rect.width * cell.rect.height;
        TENDENTIA_CHECK(std::abs(cell.rect.width * cell.rect.height -
                                 weights[cell.index] / 24 * frame.width * frame.height) < 1e-6);
        TENDENTIA_CHECK(cell.rect.x + cell.rect.width <= frame.width + 1e-6 &&
                        cell.rect.y + cell.rect.height <= frame.height + 1e-6);
    }
    TENDENTIA_CHECK(std::abs(area - frame.width * frame.height) < 1e-6);
    TENDENTIA_CHECK(squarify({}, frame).empty());

    const std::vector<double> uneven{1, 0.05, 0.05, 0.05};
    const MinSize min{.width = 40, .height = 30};
    const Rect box{.x = 0, .y = 0, .width = 120, .height = 100};
    TENDENTIA_CHECK(squarify_readable(uneven, box, 4, min).size() < 4);
    TENDENTIA_CHECK(
        squarify_readable(uneven, {.x = 0, .y = 0, .width = 9, .height = 9}, 4, min).size() == 1);
    TENDENTIA_CHECK(squarify_readable({}, box, 4, min).empty());
}

TENDENTIA_TEST("保存したマップ: Node 版と同じ操作、同じ cookie の形") {
    MapPresets presets = default_presets();
    for (const Json& step : golden().at("changes").items()) {
        change_presets(presets, step.at("action").as_string(), step.at("value").as_string());
        TENDENTIA_CHECK_TEXT(presets_text(presets), step.at("expected").as_string());
        TENDENTIA_CHECK(read_presets(presets_text(presets)) == presets);
    }
    for (const Json& cookie : golden().at("cookies").items()) {
        TENDENTIA_CHECK_TEXT(presets_text(read_presets(cookie.at("written").as_string())),
                             cookie.at("expected").as_string());
    }
    const MapPresets before = presets;
    change_presets(presets, "unknown", "1");
    change_presets(presets, "toggle", "no-such-genre");
    change_presets(presets, "open", "-1");
    TENDENTIA_CHECK(presets == before);
}

TENDENTIA_TEST("色と時刻: Node 版と同じ色相。時刻は日本時間で出す") {
    for (const auto& [id, hue] : golden().at("hues").members())
        TENDENTIA_CHECK(genre_hue(trend::genre_from_id(id).value()) == hue.as_number());
    TENDENTIA_CHECK_TEXT(time_text("2026-10-14T15:05:00.000Z"), "10/15 00:05");
    TENDENTIA_CHECK_TEXT(time_text("きのう"), "きのう");
}

TENDENTIA_TEST("マップの画面: 外から来た題名と URL は、タグにも script にもならない") {
    trend::TrendMap map;
    map.genres = {{.genre = trend::Genre::Game, .weight = 2, .count = 2}};
    map.tiles = {tile("<img src=x onerror=1>", trend::Genre::Game, 0.9, "javascript:alert(1)"),
                 tile("\"引用\"", trend::Genre::Game, 0.5, "https://example.com/?a=1&b=2")};
    map.prefs.keywords = {"猫", "犬"};
    const std::string html = map_html(map);
    TENDENTIA_CHECK(!html.contains("<img") && !html.contains("javascript:"));
    TENDENTIA_CHECK(html.contains("href=\"https://example.com/?a=1&amp;b=2\""));
    TENDENTIA_CHECK(html.contains("value=\"猫、犬\""));
    TENDENTIA_CHECK(html.contains("<option value=\"2\" selected>"));
    TENDENTIA_CHECK(html.contains("&quot;genre&quot;:&quot;game&quot;"));

    const std::string public_html = map_html(map, default_presets(), false);
    TENDENTIA_CHECK(!public_html.contains("data-prefs") && !public_html.contains("data-weight"));
    TENDENTIA_CHECK(!public_html.contains("&quot;genre&quot;")); // 開いた記録を送らない
}

TENDENTIA_TEST("マップの画面: 話題や選んだジャンルが無ければ知らせ、名前を変える間は入力欄を出す") {
    trend::TrendMap map;
    TENDENTIA_CHECK(map_html(map).contains("まだトレンドがありません"));
    map.genres = {{.genre = trend::Genre::Game, .weight = 1, .count = 1}};
    map.tiles = {tile("a", trend::Genre::Game, 1)};
    MapPresets presets = default_presets();
    change_presets(presets, "clear", "");
    TENDENTIA_CHECK(map_html(map, presets).contains("ジャンルが選ばれていません"));
    TENDENTIA_CHECK(!map_html(map, presets).contains("data-do=\"remove\""));
    change_presets(presets, "add", "");
    TENDENTIA_CHECK(map_html(map, presets).contains("data-do=\"remove\" data-value=\"1\""));
    TENDENTIA_CHECK(map_html(map, presets, true, true).contains("id=\"mapName\""));
}

TENDENTIA_TEST("リストの画面: 動きの印、失敗、11 件目からの折りたたみ、ジャンルの絞り込み") {
    trend::SourceRanking ranking;
    ranking.source = {.id = "one",
                      .name = "見本 <一>",
                      .genre = trend::Genre::Game,
                      .kind = trend::SourceKind::Rss,
                      .url = "https://one.example.com/",
                      .is_enabled = true};
    ranking.fetched_at = "2026-10-14T00:00:00.000Z";
    ranking.error = "HTTP 500";
    for (int rank = 1; rank <= 12; ++rank) {
        trend::ItemRow row;
        row.item.rank = rank;
        row.item.title = "話題" + std::to_string(rank);
        row.movement = {.status = trend::MovementStatus::Down, .delta = -3};
        row.first_seen_at = rank == 1 ? "2026-10-13T12:00:00.000Z" : "2026-10-01T00:00:00.000Z";
        ranking.items.push_back(std::move(row));
    }
    trend::Overview overview;
    TENDENTIA_CHECK(list_screen({.overview = overview, .genre = {}, .can_edit = true})
                        .str()
                        .contains("有効なソースがありません"));
    overview.genres = {{.genre = trend::Genre::Game, .highlights = {}, .sources = {ranking}},
                       {.genre = trend::Genre::Ai, .highlights = {}, .sources = {}}};
    overview.cross_hits = {{.key = "k",
                            .title = "共通",
                            .sources = {{.source_id = "a", .name = "A", .rank = 1},
                                        {.source_id = "b", .name = "B", .rank = 2}}}};
    const std::string html =
        list_screen({.overview = overview, .genre = std::nullopt, .can_edit = true}).str();
    TENDENTIA_CHECK(html.contains("見本 &lt;一&gt;") && html.contains("↓3"));
    TENDENTIA_CHECK(html.contains("最新の巡回に失敗: HTTP 500") &&
                    html.contains("取得 10/14 09:00"));
    TENDENTIA_CHECK(html.contains("残り 2 件を表示") &&
                    between(html, "tc-item hidden", "").size() == 2);
    TENDENTIA_CHECK(between(html, "tc-item-fresh", "").size() == 1);
    TENDENTIA_CHECK(html.contains("A 1位 · B 2位") && html.contains("data-refresh=\"one\""));

    const std::string only_ai =
        list_screen({.overview = overview, .genre = trend::Genre::Ai, .can_edit = false}).str();
    TENDENTIA_CHECK(!only_ai.contains("話題1") && !only_ai.contains("A 1位"));
    TENDENTIA_CHECK(!list_screen({.overview = overview, .genre = {}, .can_edit = false})
                         .str()
                         .contains("data-refresh"));
}

TENDENTIA_TEST("設定の画面: 送られた値を確かめ、直すところを日本語で返す") {
    trend::CrawlerConfig config = trend::default_crawler_config();
    const Json ok = trend::to_json(config);
    const auto read = read_settings(ok);
    TENDENTIA_CHECK(read && *read == config);
    config.sources = {new_source()};
    TENDENTIA_CHECK(config.sources[0].id != new_source().id);
    const std::string html = settings_screen(config).str();
    TENDENTIA_CHECK(html.contains("data-source-id=\"" + config.sources[0].id + "\""));
    TENDENTIA_CHECK(html.contains("<option value=\"general\" selected>"));

    const auto problem = [&](const char* name, Json value) {
        Json changed = trend::to_json(config);
        changed.set(name, std::move(value));
        const auto result = read_settings(changed);
        return result ? std::string() : result.error().message;
    };
    const auto source_problem = [&](const char* name, const char* value) {
        Json source = trend::to_json(config).at("sources").items().front();
        source.set(name, value);
        return problem("sources", Json(Json::Array{std::move(source)}));
    };
    TENDENTIA_CHECK_TEXT(problem("intervalHours", 25), "巡回間隔は 1〜24 の整数で入力してください");
    TENDENTIA_CHECK_TEXT(problem("retentionDays", 1.5),
                         "履歴の保持日数は 1〜365 の整数で入力してください");
    TENDENTIA_CHECK_TEXT(source_problem("name", "  "), "「(名前なし)」: 名前を入力してください");
    TENDENTIA_CHECK_TEXT(source_problem("url", "ftp://a.example/"),
                         "「新しいソース」: http(s) の URL を指定してください");
    TENDENTIA_CHECK(source_problem("kind", "apple_top").contains("rss.marketingtools.apple.com"));
    TENDENTIA_CHECK(source_problem("kind", "wikipedia_top").contains("ja.wikipedia.org"));
    TENDENTIA_CHECK_TEXT(source_problem("genre", "nope"), "設定の形が正しくありません");
    TENDENTIA_CHECK(!read_settings(Json()));
}

TENDENTIA_TEST("傾向と枠の画面: 記録が無ければ案内を出し、変えられない人に操作を出さない") {
    trend_store::Tendency tendency;
    TENDENTIA_CHECK(tendency_screen(tendency).str().contains("まだ記録がありません"));
    tendency.total = 4;
    tendency.genres = {{.genre = "game", .count = 3, .share = 0.75},
                       {.genre = "retired", .count = 1, .share = 0.25}};
    tendency.weekly = {{.week_start = "2026-10-12", .total = 4, .counts = {}}};
    tendency.topics = {{.title = "<b>", .genre = "game", .count = 3}};
    const std::string html = tendency_screen(tendency).str();
    TENDENTIA_CHECK(html.contains("--tm-h:248;width:75%") && html.contains("75% (3 回)"));
    TENDENTIA_CHECK(html.contains("retired") && html.contains("10-12") &&
                    html.contains("&lt;b&gt;"));

    TENDENTIA_CHECK(page(true).str().contains("settingsPanel"));
    TENDENTIA_CHECK(!page(false).str().contains("settingsPanel"));
    TENDENTIA_CHECK(!page(false).str().contains("data-refresh"));
    TENDENTIA_CHECK(page(true).str().contains("data-mode=\"outlook\""));
    TENDENTIA_CHECK(!page(false).str().contains("outlook")); // 解析は公開の画面に出さない
    TENDENTIA_CHECK(account({.cernere_url = "https://cr.example.com", .user_name = std::nullopt})
                        .str()
                        .contains("data-login=\"https://cr.example.com\""));
    TENDENTIA_CHECK(account({.cernere_url = "https://cr.example.com", .user_name = "<K>"})
                        .str()
                        .contains("&lt;K&gt; さん"));
}

TENDENTIA_TEST("見通しの画面: 幅と件数を付けて出し、出せない予測は数を書かずに理由を出す") {
    TENDENTIA_CHECK(
        outlook_screen({.outlook = nullptr, .research = nullptr, .x = nullptr, .source_names = {}})
            .str()
            .contains("まだありません"));
    analysis::Outlook outlook;
    outlook.day = analysis::day_from_text("2026-12-25").value();
    outlook.stay_shortage = "過去の話題が 3 件で、30 件に足りない";
    analysis::TopicOutlook& topic = outlook.topics.emplace_back();
    topic.topic.topic.title = "<script>星空";
    topic.topic.topic.site_count = 4;
    topic.topic.topic.genre = trend::Genre::Game;
    topic.topic.first_day = outlook.day;
    topic.stay[1] = {.topic_key = "k",
                     .subject = "stay",
                     .horizon_days = 1,
                     .value = 0.724,
                     .low = 0.6,
                     .high = 0.81,
                     .unchanged = 1,
                     .overall = 0.5,
                     .sample_count = 57,
                     .basis = "出た日",
                     .method = "stay-1"};
    topic.amounts.push_back({.source_id = "wiki",
                             .last = 12345,
                             .direction = analysis::Direction::Falling,
                             .forecasts = {}});
    analysis::TopicCause& cause = topic.cause.emplace();
    cause.cause.started_at = support::time_from_iso("2026-12-24T03:00:00.000Z").value();
    cause.cause.is_start_known = true;
    cause.cause.triggers = {{.trigger = analysis::Trigger::Release, .site_count = 3}};
    cause.cause.evidence = {{.text = "<b>発売",
                             .site = "s",
                             .site_name = "架空新聞",
                             .genre = trend::Genre::General,
                             .at = cause.cause.started_at}};
    outlook.scores.stay = {{.horizon_days = 1,
                            .count = 80,
                            .brier = 0.2,
                            .unchanged_brier = 0.4,
                            .overall_brier = 0.19}};
    topic.topic.topic.key = "星空";
    research::ResearchState state{.settings = research::default_settings(),
                                  .grok_problem = "合言葉が無い",
                                  .recent = {{.job = "T-6",
                                              .subject = "星空",
                                              .finished_on = outlook.day,
                                              .is_ok = true,
                                              .reason = {},
                                              .kept = 2,
                                              .dropped = 5}},
                                  .notes = {{"星空", {{.text = "<i>発表", .evidence = {1, 2}}}}},
                                  .population = {{"星空", {"<b>会員: 12.5万人 (架空市)"}}}};
    x_sample::XState x;
    x.problem = "X はまだつながっていません (鍵が無い)";
    x.spent = 1'505'000;
    x_sample::TopicEstimate& estimate = x.topics["星空"];
    estimate.counts = {.last_day = 1'200, .day_before = 300};
    estimate.sampled_people = 100;
    estimate.age_shortage = "年代を書いた人が 20 人で、30 人に足りない";
    estimate.groups = {
        {.group = x_sample::Group::Gamer, .lift = {.value = 2.14, .low = 1.5, .high = 3}}};
    estimate.speaking = {.value = 900, .low = 604, .high = 1'200};
    const std::string html =
        outlook_screen(
            {.outlook = &outlook, .research = &state, .x = &x, .source_names = {{"wiki", "百科"}}})
            .str();
    TENDENTIA_CHECK(html.contains("&lt;i&gt;発表 <span class=\"muted\">[1][2]"));
    TENDENTIA_CHECK(html.contains("Grok の仕事は止まっています: 合言葉が無い"));
    TENDENTIA_CHECK(html.contains("2026-12-25 話題の理由と背景: 使えた 2 件、捨てた 5 件"));
    TENDENTIA_CHECK(!html.contains(" checked"));
    TENDENTIA_CHECK(html.contains("2026-12-25 の朝") && html.contains("&lt;script&gt;星空"));
    TENDENTIA_CHECK(html.contains("72%") && html.contains("60%〜81%") &&
                    html.contains("出た日 の話題 57 件から"));
    TENDENTIA_CHECK(html.contains("7 日後</span><span class=\"muted\">出せない"));
    TENDENTIA_CHECK(html.contains("百科: 12,345、これから減りそう"));
    TENDENTIA_CHECK(html.contains("きっかけの候補: 発売 (3 媒体)。12/24 12:00 ごろから広がった"));
    TENDENTIA_CHECK(html.contains("&lt;b&gt;発売 <span class=\"muted\">架空新聞・12/24 12:00"));
    TENDENTIA_CHECK(html.contains("30 件に足りない"));
    TENDENTIA_CHECK(
        html.contains("24 時間で 1,200 件 (その前は 300 件)。声を出した人: 600人〜1,200人"));
    TENDENTIA_CHECK(html.contains("年代の差はまだ出せない: 年代を書いた人が 20 人で"));
    TENDENTIA_CHECK(html.contains("ゲームをする人: ふだんの 2.1 倍 (1.5〜3.0)"));
    TENDENTIA_CHECK(html.contains("<li>&lt;b&gt;会員: 12.5万人 (架空市)</li>"));
    TENDENTIA_CHECK(html.contains("X はまだつながっていません (鍵が無い)") &&
                    html.contains("今月使った額は 1.50 ドル、この量で 30 日取ると約 128.13 ドル"));
    TENDENTIA_CHECK(
        html.contains("ゲームをする人で、X も使う人</p>")); // 話題の分野の、刺さりうる人
    TENDENTIA_CHECK(html.contains("趣味で本を読む人で、X も使う人</h3>") &&
                    html.contains("総務省 社会生活基本調査 令和 3 年"));
    TENDENTIA_CHECK(html.contains("<strong>目安にならない</strong>")); // 全体の割合に負けている
}
