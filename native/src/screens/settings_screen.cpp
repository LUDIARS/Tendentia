// Domain: trend-crawler
#include "screens/settings_screen.h"

#include "screens/look.h"

#include <portus/id.hpp>
#include <portus/text.hpp>
#include <portus/web/net/web_url.hpp>
#include <portus/web/text/shape_check.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

namespace tendentia::screens {
namespace {

using portus::Json;
using portus::markup::checked;
using portus::markup::html;
using portus::markup::Html;
using portus::markup::selected;

Html genre_options(trend::Genre chosen) {
    Html options;
    for (const trend::Genre genre : trend::all_genres()) {
        options += html(R"(<option value="{}" {}>{}</option>)", trend::genre_id(genre),
                        selected(genre == chosen), trend::genre_label(genre));
    }
    return options;
}

Html kind_options(trend::SourceKind chosen) {
    Html options;
    for (const std::string_view id : trend::source_kind_ids()) {
        const std::optional<trend::SourceKind> kind = trend::source_kind_from_id(id);
        if (!kind) continue;
        options += html(R"(<option value="{}" {}>{}</option>)", id, selected(*kind == chosen),
                        kind_label(*kind));
    }
    return options;
}

// [a-z-]+.wikipedia.org
bool is_wikipedia(std::string_view host) {
    constexpr std::string_view kSuffix = ".wikipedia.org";
    if (!host.ends_with(kSuffix) || host.size() == kSuffix.size()) return false;
    return std::ranges::all_of(host.substr(0, host.size() - kSuffix.size()),
                               [](char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
}

// 直すところ。問題が無ければ空
std::string problem_of(const Json& source) {
    const std::string_view name = portus::ecma_trim(source.at("name").as_string());
    const std::string where = "「" + std::string(name.empty() ? "(名前なし)" : name) + "」: ";
    if (name.empty()) return where + "名前を入力してください";
    const auto url = portus::web::net::parse_web_url(source.at("url").as_string());
    if (!url || (url->protocol != "https:" && url->protocol != "http:"))
        return where + "http(s) の URL を指定してください";
    const std::string& kind = source.at("kind").as_string();
    if (kind == trend::source_kind_id(trend::SourceKind::AppleTop) &&
        url->hostname != "rss.marketingtools.apple.com" &&
        url->hostname != "rss.applemarketingtools.com")
        return where + "Apple ランキングは rss.marketingtools.apple.com の URL が必要です";
    if (kind == trend::source_kind_id(trend::SourceKind::WikipediaTop) &&
        !is_wikipedia(url->hostname))
        return where + "Wikipedia は https://ja.wikipedia.org のような URL が必要です";
    return {};
}

std::string number_problem(const Json& written, const char* name, std::string_view label, int max) {
    const Json& value = written.at(name);
    const double number = value.as_number(0); // 数でなければ範囲の外になる
    if (number >= 1 && number <= max && std::trunc(number) == number) return {};
    return std::string(label) + "は 1〜" + std::to_string(max) + " の整数で入力してください";
}

std::string settings_problem(const Json& written) {
    constexpr int kMaxHours = 24;
    constexpr int kMaxDays = 365;
    for (std::string problem :
         {number_problem(written, "intervalHours", "巡回間隔", kMaxHours),
          number_problem(written, "itemsPerSource", "1 ソースの件数", trend::kMaxItemsPerSource),
          number_problem(written, "retentionDays", "履歴の保持日数", kMaxDays)})
        if (!problem.empty()) return problem;
    for (const Json& source : written.at("sources").items())
        if (std::string problem = problem_of(source); !problem.empty()) return problem;
    return {};
}

} // namespace

Html source_row(const trend::Source& source) {
    return html(
        R"(<div class="tc-source-row" data-source-id="{}">)"
        R"(<label><span>名前</span><input data-field="name" type="text" maxlength="80" value="{}"></label>)"
        R"(<label><span>ジャンル</span><select data-field="genre">{}</select></label>)"
        R"(<label><span>種類</span><select data-field="kind">{}</select></label>)"
        R"(<label><span>有効</span><input data-field="enabled" type="checkbox" {}></label>)"
        R"(<label class="tc-source-wide"><span>URL</span><input data-field="url" type="url" value="{}"></label>)"
        R"(<button type="button" class="ghost tc-source-remove" data-remove-source>削除</button></div>)",
        source.id, source.name, genre_options(source.genre), kind_options(source.kind),
        checked(source.is_enabled), source.url);
}

trend::Source new_source() {
    return {.id = "source-" + portus::uuidv4(),
            .name = "新しいソース",
            .genre = trend::Genre::General,
            .kind = trend::SourceKind::Rss,
            .url = "https://example.com/feed.xml",
            .is_enabled = true};
}

Html settings_screen(const trend::CrawlerConfig& config) {
    Html rows;
    for (const trend::Source& source : config.sources) rows += source_row(source);
    return html(
        R"(<div id="settingsForm" data-defaults-version="{}"><div class="tc-settings-head">)"
        R"(<label><span>自動で巡回</span><input data-setting="enabled" type="checkbox" {}></label>)"
        R"(<label><span>巡回間隔 (時間)</span><input data-setting="intervalHours" type="number" min="1" max="24" value="{}"></label>)"
        R"(<label><span>1 ソースの件数</span><input data-setting="itemsPerSource" type="number" min="1" max="50" value="{}"></label>)"
        R"(<label><span>履歴の保持日数</span><input data-setting="retentionDays" type="number" min="1" max="365" value="{}"></label>)"
        R"(<button type="button" class="ghost" data-add-source>+ ソースを追加</button></div>)"
        R"(<p class="tc-caution">RSS / Atom ならどのサイトでも追加できます (並び順を順位として扱います)。)"
        R"(Apple ランキングは URL の国コード・種類・件数を変えると別のランキングになります。</p>)"
        R"(<div id="settingsSources">{}</div><div class="tc-settings-actions">)"
        R"(<button type="button" data-save-settings>設定を保存</button>)"
        R"(<span id="settingsStatus" class="muted"></span></div></div>)",
        config.defaults_version, checked(config.is_enabled), config.interval_hours,
        config.items_per_source, config.retention_days, rows);
}

support::Expected<trend::CrawlerConfig> read_settings(const Json& written) {
    if (std::string problem = settings_problem(written); !problem.empty())
        return support::failure(std::move(problem));
    portus::web::js::ShapeChecker check;
    std::optional<trend::CrawlerConfig> config = trend::read_crawler_config(written, check);
    if (!config) return support::failure("設定の形が正しくありません");
    return *std::move(config);
}

} // namespace tendentia::screens
