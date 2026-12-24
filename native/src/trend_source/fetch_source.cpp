// Domain: trend-crawler
#include "trend_source/fetch_source.h"

#include "trend_source/ranking_builder.h"

#include <portus/net.hpp>
#include <portus/web/charset/decode.hpp>
#include <portus/web/net/public_fetch.hpp>

#include <chrono>
#include <exception>
#include <utility>

namespace tendentia::trend_source {
namespace {

constexpr const char* kUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) TendentiaTrendCrawler/1.0";
constexpr std::string_view kJsonAccept = "application/json, */*;q=0.5";
constexpr std::string_view kFeedAccept =
    "application/rss+xml, application/atom+xml, application/xml, text/xml, */*;q=0.5";

using Text = support::Expected<std::string>;
using Parser = support::Expected<Ranking> (*)(std::string_view, std::size_t);

support::Expected<Ranking> parsed(const Text& body, std::size_t limit, Parser parse) {
    if (!body) return support::Unexpected(body.error());
    return parse(*body, limit);
}

Text get_public_page(const std::string& url, std::string_view accept,
                     const portus::web::net::CancelFlag& cancel) {
    portus::web::net::PublicFetchOptions options;
    options.accept = accept;
    options.accept_language = "ja,en;q=0.8";
    options.user_agent = kUserAgent;
    options.cancel = cancel;
    try {
        return portus::web::net::fetch_public_text(url, options).text;
    } catch (const std::exception& error) {
        return support::failure(error.what());
    }
}

Text post_json(const std::string& url, const std::string& json,
               const portus::web::net::CancelFlag& cancel) {
    constexpr std::chrono::milliseconds kTimeout{20'000};
    constexpr std::size_t kMaxBytes = 2 * 1024 * 1024;
    portus::FetchRequest request;
    request.method = "POST";
    request.headers = {{"Content-Type", "application/json"},
                       {"Accept", "application/json"},
                       {"User-Agent", kUserAgent}};
    request.body = json;
    request.timeout_ms = static_cast<int>(kTimeout.count());
    request.max_response_bytes = kMaxBytes;
    request.cancel = cancel;
    try {
        const portus::FetchResponse response = portus::fetch(url, request);
        if (!response.ok()) return support::failure("HTTP " + std::to_string(response.status));
        return portus::web::charset::decode(response.body, "utf-8").value_or(std::string());
    } catch (const std::exception& error) {
        return support::failure(error.what());
    }
}

support::Expected<Ranking> fetch_wikipedia(const trend::Source& source, std::size_t limit,
                                           support::UtcTime now, const PageAccess& pages) {
    // 前日の集計がまだ無い (404) ことがあるので、1 日だけ前に戻ってやり直す
    support::Expected<Ranking> ranking = support::failure("");
    for (const int days_back : {1, 2}) {
        const Text url = wikipedia_top_url(source.url, now, days_back);
        if (!url) return support::Unexpected(url.error());
        const Text body = pages.get(*url, kJsonAccept);
        if (body) return parse_wikipedia_top(*body, source.url, limit);
        ranking = support::Unexpected(body.error());
        if (!body.error().message.contains("HTTP 404")) break;
    }
    return ranking;
}

support::Expected<Ranking> fetch_hacker_news(std::size_t limit, const PageAccess& pages) {
    const std::string api(kHackerNewsApi);
    const Text top = pages.get(api + "/topstories.json", kJsonAccept);
    if (!top) return support::Unexpected(top.error());
    const auto ids = parse_hacker_news_ids(*top, limit);
    if (!ids) return support::Unexpected(ids.error());
    Ranking ranking;
    for (const std::string& id : *ids) {
        // 取れない記事は飛ばす
        const Text body = pages.get(api + "/item/" + id + ".json", kJsonAccept);
        if (!body) continue;
        if (std::optional<trend::RawItem> item = parse_hacker_news_item(*body))
            add_item(ranking, *std::move(item));
    }
    return ranking;
}

support::Expected<Ranking> fetch_narou(const trend::Source& source, std::size_t limit,
                                       const PageAccess& pages) {
    const Text url = narou_request_url(source.url, limit);
    if (!url) return support::Unexpected(url.error());
    const Text body = pages.get(*url, kJsonAccept);
    if (!body) return support::Unexpected(body.error());
    return parse_narou(*body, source.url, limit);
}

support::Expected<Ranking> fetch_anilist(AnilistMedia media, std::size_t limit,
                                         const PageAccess& pages) {
    return parsed(pages.post(std::string(kAnilistEndpoint), anilist_query(media, limit)), limit,
                  parse_anilist);
}

} // namespace

PageAccess public_pages(portus::web::net::CancelFlag cancel) {
    return {
        .get = [cancel](const std::string& url,
                        std::string_view accept) { return get_public_page(url, accept, cancel); },
        .post = [cancel](const std::string& url,
                         const std::string& json) { return post_json(url, json, cancel); }};
}

support::Expected<Ranking> fetch_source(const trend::Source& source, std::size_t limit,
                                        support::UtcTime now, const PageAccess& pages) {
    switch (source.kind) {
        case trend::SourceKind::Rss:
            return parsed(pages.get(source.url, kFeedAccept), limit, parse_feed);
        case trend::SourceKind::AppleTop:
            return parsed(pages.get(source.url, kJsonAccept), limit, parse_apple_top);
        case trend::SourceKind::WikipediaTop: return fetch_wikipedia(source, limit, now, pages);
        case trend::SourceKind::AnilistAnime:
            return fetch_anilist(AnilistMedia::Anime, limit, pages);
        case trend::SourceKind::AnilistManga:
            return fetch_anilist(AnilistMedia::Manga, limit, pages);
        case trend::SourceKind::HackerNewsTop: return fetch_hacker_news(limit, pages);
        case trend::SourceKind::NarouRanking: break;
    }
    return fetch_narou(source, limit, pages);
}

} // namespace tendentia::trend_source
