// Domain: trend-crawler
#pragma once
// 取得元の応答を順位付きの一覧にする。通信はしない。読めない応答は、画面にそのまま出る文で失敗にする
#include "support/expected.h"
#include "support/utc_time.h"
#include "trend/types.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::trend_source {

using Ranking = std::vector<trend::RawItem>;

// RSS 1.0 (RDF) / RSS 2.0 / Atom。Google トレンドの検索数と、はてブの数は指標にする
[[nodiscard]] support::Expected<Ranking> parse_feed(std::string_view xml, std::size_t limit);

[[nodiscard]] support::Expected<Ranking> parse_apple_top(std::string_view json, std::size_t limit);

// 前日 (UTC) の閲覧数の一覧。集計がまだのことがあるので、days_back でさらに前の日も指せる
[[nodiscard]] support::Expected<std::string> wikipedia_top_url(const std::string& site_url,
                                                               support::UtcTime now, int days_back);
[[nodiscard]] support::Expected<Ranking> parse_wikipedia_top(std::string_view json,
                                                             const std::string& site_url,
                                                             std::size_t limit);

enum class AnilistMedia { Anime, Manga };
inline constexpr std::string_view kAnilistEndpoint = "https://graphql.anilist.co";
[[nodiscard]] std::string anilist_query(AnilistMedia media, std::size_t limit);
[[nodiscard]] support::Expected<Ranking> parse_anilist(std::string_view json, std::size_t limit);

inline constexpr std::string_view kHackerNewsApi = "https://hacker-news.firebaseio.com/v0";
[[nodiscard]] support::Expected<std::vector<std::string>> parse_hacker_news_ids(
    std::string_view json, std::size_t limit);
// 記事 1 件の応答。消えた記事と、題名の無いものは nullopt。順位は呼ぶ側が付ける
[[nodiscard]] std::optional<trend::RawItem> parse_hacker_news_item(std::string_view json);

// 返してもらう項目と件数を付けた、小説家になろう API の URL
[[nodiscard]] support::Expected<std::string> narou_request_url(const std::string& source_url,
                                                               std::size_t limit);
// 並び順 (order) は source_url から読む
[[nodiscard]] support::Expected<Ranking> parse_narou(std::string_view json,
                                                     const std::string& source_url,
                                                     std::size_t limit);

} // namespace tendentia::trend_source
