// Domain: trend-analysis
#include "analysis/source_book.h"

#include "trend/trend_key.h"

#include <portus/web/net/web_url.hpp>

#include <cstddef>
#include <string_view>
#include <utility>

namespace tendentia::analysis {
namespace {

// 題名がそのまま話題の名前になる取得元か。残りは見出しが並ぶ
bool lists_names(const trend::Source& source, std::string_view host) {
    switch (source.kind) {
        case trend::SourceKind::AppleTop:
        case trend::SourceKind::WikipediaTop:
        case trend::SourceKind::AnilistAnime:
        case trend::SourceKind::AnilistManga:
        case trend::SourceKind::NarouRanking: return true;
        case trend::SourceKind::HackerNewsTop: return false;
        case trend::SourceKind::Rss: break;
    }
    return host.starts_with("trends.google.");
}

void add_search_words(const trend::Source& source, WordSet& words) {
    constexpr std::string_view kOpen = "「";
    constexpr std::string_view kClose = "」";
    const std::size_t open = source.name.find(kOpen);
    const std::size_t close = source.name.find(kClose);
    if (open == std::string::npos || close == std::string::npos || close < open) return;
    const std::string written =
        source.name.substr(open + kOpen.size(), close - open - kOpen.size());
    for (const Term& term : terms_in(written)) words.insert(term.key);
}

SourceFacts facts_of(const trend::Source& source) {
    const std::string host = portus::web::net::host_name_of(source.url);
    return {.site = host.empty() ? source.id : host,
            .name = source.name,
            .is_name = lists_names(source, host),
            .is_news_search = host == "news.google.com",
            .is_user_posts =
                host.ends_with("reddit.com") || source.kind == trend::SourceKind::HackerNewsTop};
}

} // namespace

PlacedHeadline place_headline(std::string_view title, const SourceFacts& facts) {
    Headline headline = split_publisher(title);
    if (!facts.is_news_search || !headline.publisher)
        return {.text = std::move(headline.text), .site = facts.site, .site_name = facts.name};
    return {.text = std::move(headline.text),
            .site = trend::trend_key(*headline.publisher),
            .site_name = *std::move(headline.publisher)};
}

SourceBook::SourceBook(const trend::CrawlerConfig& config) {
    for (const trend::Source& source : config.sources) {
        facts_.emplace(source.id, facts_of(source));
        add_search_words(source, search_words_);
    }
}

SourceFacts SourceBook::facts(const std::string& source_id) const {
    const auto found = facts_.find(source_id);
    return found == facts_.end() ? SourceFacts{.site = source_id, .name = source_id}
                                 : found->second;
}

} // namespace tendentia::analysis
