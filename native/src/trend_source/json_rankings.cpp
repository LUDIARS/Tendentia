// Domain: trend-crawler
#include "trend/json_text.h"
#include "trend_source/ranking_builder.h"

#include <portus/web/net/web_url.hpp>
#include <portus/web/text/grouped_number.hpp>
#include <portus/web/text/text.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <utility>

namespace tendentia::trend_source {
namespace {

namespace js = portus::web::js;
namespace url = portus::web::url;
using portus::Json;

constexpr std::size_t kMaxRequested = 50; // どの API も、1 度に返すのは 50 件まで頼む

std::optional<std::string> with_prefix(std::string text, std::string_view prefix) {
    return text.starts_with(prefix) ? std::optional(std::move(text)) : std::nullopt;
}

bool is_whole(const Json& value) {
    return value.is_number() && std::trunc(value.as_number()) == value.as_number();
}

// ---- 小説家になろう ----

constexpr std::string_view kNarouHost = "api.syosetu.com";
constexpr std::string_view kNarouDefaultOrder = "dailypoint";

struct NarouPointView {
    std::string_view order;
    std::string_view field;
    std::string_view label;
};
constexpr std::array<NarouPointView, 4> kNarouPoints{{{"dailypoint", "daily_point", "日間"},
                                                      {"weeklypoint", "weekly_point", "週間"},
                                                      {"monthlypoint", "monthly_point", "月間"},
                                                      {"hyoka", "global_point", "総合"}}};

std::string narou_order(const std::string& source_url) {
    const std::optional<url::Url> parsed = url::parse(source_url);
    std::optional<std::string> order;
    if (parsed) order = url::query_get(url::parse_query(parsed->search), "order");
    return order.value_or(std::string(kNarouDefaultOrder));
}

// URLSearchParams.set
void set_query(url::QueryList& query, std::string_view name, std::string value) {
    const auto first = std::ranges::find(query, name, &url::QueryList::value_type::first);
    if (first == query.end()) {
        query.emplace_back(name, std::move(value));
        return;
    }
    first->second = std::move(value);
    query.erase(std::remove_if(first + 1, query.end(),
                               [&](const auto& entry) { return entry.first == name; }),
                query.end());
}

// /^N[0-9A-Z]+$/i なら小文字にしたもの
std::optional<std::string> narou_code(const Json& value) {
    std::string code = value.as_string();
    for (char& c : code) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    const bool is_code =
        code.size() > 1 && code.front() == 'n' && std::ranges::all_of(code, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        });
    return is_code ? std::optional(std::move(code)) : std::nullopt;
}

std::optional<std::string> narou_metric(const Json& entry, std::string_view order) {
    const auto point = std::ranges::find(kNarouPoints, order, &NarouPointView::order);
    if (point == kNarouPoints.end() || !entry.at(point->field).is_number()) return std::nullopt;
    return std::format("{} {} pt", point->label,
                       js::grouped_number(entry.at(point->field).as_number()));
}

// ---- Wikipedia ----

std::optional<std::string> wikipedia_language(const std::string& site_url) {
    constexpr std::string_view kDomain = ".wikipedia.org";
    std::string host = portus::web::net::host_name_of(site_url);
    if (!host.ends_with(kDomain)) return std::nullopt;
    host.resize(host.size() - kDomain.size());
    const bool is_language = !host.empty() && std::ranges::all_of(host, [](char c) {
        return (c >= 'a' && c <= 'z') || c == '-';
    });
    return is_language ? std::optional(std::move(host)) : std::nullopt;
}

// メインページ、特別ページ、名前空間の付いたページは、話題ではない
bool is_topic(std::string_view article) {
    return !article.empty() && !article.contains(':') && article != "メインページ" &&
           article != "Main_Page" && article != "-";
}

} // namespace

support::Expected<Ranking> parse_apple_top(std::string_view json, std::size_t limit) {
    const std::optional<Json> body = trend::parse_json(json);
    if (!body) return support::failure("Apple ランキングの JSON が読めませんでした");
    const Json& results = body->at("feed").at("results");
    if (!results.is_array()) return support::failure("Apple ランキングに results がありません");
    Ranking ranking;
    for (const Json& result : results.items()) {
        if (ranking.size() >= limit) break;
        std::string title = trimmed_text(result.at("name"));
        if (title.empty()) continue;
        add_item(ranking, {.rank = 0,
                           .title = std::move(title),
                           .subtitle = none_if_empty(trimmed_text(result.at("artistName"))),
                           .url = with_prefix(trimmed_text(result.at("url")), "https://"),
                           .metric = std::nullopt});
    }
    return ranking;
}

support::Expected<std::string> wikipedia_top_url(const std::string& site_url, support::UtcTime now,
                                                 int days_back) {
    const std::optional<std::string> language = wikipedia_language(site_url);
    if (!language) return support::failure("Wikipedia の URL ではありません: " + site_url);
    const std::chrono::year_month_day day{std::chrono::floor<std::chrono::days>(now) -
                                          std::chrono::days(days_back)};
    return std::format(
        "https://wikimedia.org/api/rest_v1/metrics/pageviews/top/{}.wikipedia/"
        "all-access/{}/{:02}/{:02}",
        *language, static_cast<int>(day.year()), static_cast<unsigned>(day.month()),
        static_cast<unsigned>(day.day()));
}

support::Expected<Ranking> parse_wikipedia_top(std::string_view json, const std::string& site_url,
                                               std::size_t limit) {
    const std::optional<Json> body = trend::parse_json(json);
    if (!body) return support::failure("Wikipedia ランキングの JSON が読めませんでした");
    const Json::Array& days = body->at("items").items();
    if (days.empty() || !days.front().at("articles").is_array())
        return support::failure("Wikipedia ランキングに articles がありません");
    const std::optional<url::Url> site = url::parse(site_url);
    const std::string origin = site ? site->origin() : std::string();
    Ranking ranking;
    for (const Json& entry : days.front().at("articles").items()) {
        if (ranking.size() >= limit) break;
        const std::string& article = entry.at("article").as_string();
        if (!is_topic(article)) continue;
        std::string title = article;
        std::ranges::replace(title, '_', ' ');
        const Json& views = entry.at("views");
        add_item(ranking,
                 {.rank = 0,
                  .title = std::move(title),
                  .subtitle = std::nullopt,
                  .url = origin + "/wiki/" + url::encode_uri_component(article),
                  .metric = views.is_number()
                                ? std::optional(js::grouped_number(views.as_number()) + " 閲覧")
                                : std::nullopt});
    }
    return ranking;
}

std::string anilist_query(AnilistMedia media, std::size_t limit) {
    constexpr const char* kQuery =
        "query ($perPage: Int, $type: MediaType) { Page(perPage: $perPage) { media(sort: "
        "TRENDING_DESC, type: $type, isAdult: false) { title { native romaji english } siteUrl "
        "trending popularity } } }";
    return Json::object(
               {{"query", kQuery},
                {"variables",
                 Json::object({{"perPage", std::clamp<std::size_t>(limit, 1, kMaxRequested)},
                               {"type", media == AnilistMedia::Anime ? "ANIME" : "MANGA"}})}})
        .dump();
}

support::Expected<Ranking> parse_anilist(std::string_view json, std::size_t limit) {
    const std::optional<Json> body = trend::parse_json(json);
    if (!body) return support::failure("AniList の応答が JSON ではありません");
    if (const Json::Array& errors = body->at("errors").items(); !errors.empty()) {
        return support::failure(
            "AniList: " +
            none_if_empty(trimmed_text(errors.front().at("message"))).value_or("error"));
    }
    const Json& media = body->at("data").at("Page").at("media");
    if (!media.is_array()) return support::failure("AniList の応答に media がありません");
    Ranking ranking;
    for (const Json& entry : media.items()) {
        if (ranking.size() >= limit) break;
        const Json& titles = entry.at("title");
        const std::string native = trimmed_text(titles.at("native"));
        const std::string romaji = trimmed_text(titles.at("romaji"));
        const std::string english = trimmed_text(titles.at("english"));
        const std::string& other = english.empty() ? romaji : english;
        const std::string& title = !native.empty() ? native : !romaji.empty() ? romaji : english;
        if (title.empty()) continue;
        const Json& trending = entry.at("trending");
        add_item(
            ranking,
            {.rank = 0,
             .title = title,
             .subtitle = native.empty() ? std::nullopt
                                        : none_if_empty(js::slice_units(other, kMaxTitleUnits)),
             .url = with_prefix(trimmed_text(entry.at("siteUrl")), "https://anilist.co/"),
             .metric =
                 trending.is_number() ? std::optional("trend " + trending.dump()) : std::nullopt});
    }
    return ranking;
}

support::Expected<std::vector<std::string>> parse_hacker_news_ids(std::string_view json,
                                                                  std::size_t limit) {
    const std::optional<Json> body = trend::parse_json(json);
    if (!body) return support::failure("Hacker News の topstories が JSON ではありません");
    if (!body->is_array())
        return support::failure("Hacker News の topstories が配列ではありません");
    std::vector<std::string> ids;
    for (const Json& id : body->items()) {
        if (ids.size() >= limit) break;
        if (is_whole(id)) ids.push_back(id.dump());
    }
    return ids;
}

std::optional<trend::RawItem> parse_hacker_news_item(std::string_view json) {
    const std::optional<Json> item = trend::parse_json(json);
    if (!item) return std::nullopt;
    std::string title = trimmed_text(item->at("title"));
    if (title.empty()) return std::nullopt;
    std::optional<std::string> address;
    if (const std::string& link = item->at("url").as_string();
        portus::web::net::has_web_scheme(link)) {
        address = link;
    } else if (is_whole(item->at("id"))) {
        address = "https://news.ycombinator.com/item?id=" + item->at("id").dump();
    }
    std::string metric;
    if (item->at("score").is_number()) metric = item->at("score").dump() + " points";
    if (item->at("descendants").is_number()) {
        metric += metric.empty() ? "" : " · ";
        metric += item->at("descendants").dump() + " comments";
    }
    return trend::RawItem{.rank = 0,
                          .title = std::move(title),
                          .subtitle = std::nullopt,
                          .url = std::move(address),
                          .metric = none_if_empty(std::move(metric))};
}

support::Expected<std::string> narou_request_url(const std::string& source_url, std::size_t limit) {
    std::optional<url::Url> parsed = url::parse(source_url);
    if (!parsed || parsed->hostname != kNarouHost)
        return support::failure("小説家になろう API の URL ではありません: " + source_url);
    url::QueryList query = url::parse_query(parsed->search);
    set_query(query, "out", "json");
    set_query(query, "of", "t-n-w-dp-wp-mp-gp");
    set_query(query, "lim", std::to_string(std::clamp<std::size_t>(limit, 1, kMaxRequested)));
    if (!url::query_get(query, "order")) set_query(query, "order", std::string(kNarouDefaultOrder));
    parsed->search = "?" + url::serialize_query(query);
    return parsed->href();
}

support::Expected<Ranking> parse_narou(std::string_view json, const std::string& source_url,
                                       std::size_t limit) {
    constexpr std::size_t kMaxWriterUnits = 120;
    const std::optional<Json> body = trend::parse_json(json);
    if (!body) return support::failure("小説家になろう API の応答が JSON ではありません");
    if (!body->is_array()) return support::failure("小説家になろう API の応答が配列ではありません");
    const std::string order = narou_order(source_url);
    Ranking ranking;
    for (const Json& entry : body->items()) {
        if (ranking.size() >= limit) break;
        std::string title = trimmed_text(entry.at("title"));
        if (title.empty()) continue; // 先頭は全体の件数だけ
        const std::optional<std::string> code = narou_code(entry.at("ncode"));
        add_item(
            ranking,
            {.rank = 0,
             .title = std::move(title),
             .subtitle =
                 none_if_empty(js::slice_units(trimmed_text(entry.at("writer")), kMaxWriterUnits)),
             .url = code ? std::optional("https://ncode.syosetu.com/" + *code + "/") : std::nullopt,
             .metric = narou_metric(entry, order)});
    }
    return ranking;
}

} // namespace tendentia::trend_source
