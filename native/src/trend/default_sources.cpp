// Domain: trend-crawler
#include "trend/default_sources.h"

#include <portus/web/net/url.hpp>

#include <algorithm>
#include <string>
#include <string_view>

namespace tendentia::trend {
namespace {

constexpr std::string_view kJapanese = "&hl=ja&gl=JP&ceid=JP:ja";
constexpr std::string_view kEnglish = "&hl=en-US&gl=US&ceid=US:en";

// Google ニュースの検索結果の RSS。公開のランキングが無いジャンルは、報道から拾う
std::string news_search(std::string_view words, std::string_view region, std::string_view period) {
    std::string query(words);
    query.append(" when:").append(period);
    return "https://news.google.com/rss/search?q=" + portus::web::url::encode_uri_component(query) +
           std::string(region);
}

// clang-format off
std::vector<DefaultSourceRelease> make_releases() {
    return {
        {1, {
            {"google-trends-jp", "Google トレンド (日本・急上昇)", Genre::General, SourceKind::Rss, "https://trends.google.co.jp/trending/rss?geo=JP"},
            {"wikipedia-ja", "Wikipedia 日本語版 (前日の閲覧数)", Genre::General, SourceKind::WikipediaTop, "https://ja.wikipedia.org"},
            {"hatena-all", "はてブ 総合", Genre::General, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry.rss"},
            {"hatena-social", "はてブ 世の中", Genre::News, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/social.rss"},
            {"hatena-economics", "はてブ 政治と経済", Genre::News, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/economics.rss"},
            {"hatena-it", "はてブ テクノロジー", Genre::Tech, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/it.rss"},
            {"zenn", "Zenn トレンド", Genre::Tech, SourceKind::Rss, "https://zenn.dev/feed"},
            {"hacker-news", "Hacker News", Genre::Tech, SourceKind::HackerNewsTop, "https://news.ycombinator.com"},
            {"product-hunt", "Product Hunt", Genre::Tech, SourceKind::Rss, "https://www.producthunt.com/feed"},
            {"hatena-game", "はてブ アニメとゲーム", Genre::Game, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/game.rss"},
            {"reddit-gaming", "Reddit r/gaming (今日の上位)", Genre::Game, SourceKind::Rss, "https://www.reddit.com/r/gaming/top/.rss?t=day"},
            {"anilist-anime", "AniList アニメ (トレンド順)", Genre::Anime, SourceKind::AnilistAnime, "https://anilist.co/search/anime/trending"},
            {"anilist-manga", "AniList マンガ (トレンド順)", Genre::Manga, SourceKind::AnilistManga, "https://anilist.co/search/manga/trending"},
            {"apple-music-jp", "Apple Music トップソング (日本)", Genre::Music, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/music/most-played/50/songs.json"},
            {"app-store-free-jp", "App Store 無料アプリ (日本)", Genre::App, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/apps/top-free/50/apps.json"},
            {"app-store-paid-jp", "App Store 有料アプリ (日本)", Genre::App, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/apps/top-paid/50/apps.json"},
            {"apple-books-paid-jp", "Apple Books 有料 (日本)", Genre::Book, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/books/top-paid/50/books.json"},
            {"hatena-entertainment", "はてブ エンタメ", Genre::Entertainment, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/entertainment.rss"},
            {"hatena-fun", "はてブ おもしろ", Genre::Entertainment, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/fun.rss"},
            {"apple-podcasts-jp", "Apple Podcasts トップ番組 (日本)", Genre::Entertainment, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/podcasts/top/50/podcasts.json"},
            {"hatena-life", "はてブ 暮らし", Genre::Life, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/life.rss"},
            {"hatena-knowledge", "はてブ 学び", Genre::Life, SourceKind::Rss, "https://b.hatena.ne.jp/hotentry/knowledge.rss"},
            {"google-trends-us", "Google トレンド (米国・急上昇)", Genre::Global, SourceKind::Rss, "https://trends.google.com/trending/rss?geo=US"},
            {"reddit-popular", "Reddit r/popular", Genre::Global, SourceKind::Rss, "https://www.reddit.com/r/popular/.rss"},
            {"wikipedia-en", "Wikipedia 英語版 (前日の閲覧数)", Genre::Global, SourceKind::WikipediaTop, "https://en.wikipedia.org"},
        }},
        {2, {
            {"youth-gn-genz", "Google ニュース「Z世代 トレンド」", Genre::Youth, SourceKind::Rss, news_search("Z世代 トレンド", kJapanese, "7d")},
            {"youth-gn-tiktok", "Google ニュース「TikTok 流行」", Genre::Youth, SourceKind::Rss, news_search("TikTok 流行", kJapanese, "7d")},
            {"youth-gn-highschool", "Google ニュース「女子高生 流行」", Genre::Youth, SourceKind::Rss, news_search("女子高生 流行", kJapanese, "7d")},
            {"youth-gn-slang", "Google ニュース「若者言葉」", Genre::Youth, SourceKind::Rss, news_search("若者言葉", kJapanese, "7d")},
            {"youth-gn-genz-en", "Google News \"Gen Z trend\" (英語圏)", Genre::Youth, SourceKind::Rss, news_search("Gen Z trend", kEnglish, "7d")},
            {"reddit-genz", "Reddit r/GenZ (今日の上位)", Genre::Youth, SourceKind::Rss, "https://www.reddit.com/r/GenZ/top/.rss?t=day"},
        }},
        {3, {
            {"yahoo-business", "Yahoo!ニュース 経済", Genre::Stock, SourceKind::Rss, "https://news.yahoo.co.jp/rss/topics/business.xml"},
            {"gn-stock-surge", "Google ニュース「株価 急騰」", Genre::Stock, SourceKind::Rss, news_search("株価 急騰", kJapanese, "1d")},
            {"gn-nikkei", "Google ニュース「日経平均」", Genre::Stock, SourceKind::Rss, news_search("日経平均 株価", kJapanese, "1d")},
            {"gn-us-stock", "Google ニュース「米国株」", Genre::Stock, SourceKind::Rss, news_search("米国株 相場", kJapanese, "1d")},
            {"yahoo-it", "Yahoo!ニュース IT", Genre::Tech, SourceKind::Rss, "https://news.yahoo.co.jp/rss/topics/it.xml"},
            {"itmedia-news", "ITmedia NEWS", Genre::Tech, SourceKind::Rss, "https://rss.itmedia.co.jp/rss/2.0/news_bursts.xml"},
            {"itmedia-aiplus", "ITmedia AI+", Genre::Ai, SourceKind::Rss, "https://rss.itmedia.co.jp/rss/2.0/aiplus.xml"},
            {"gn-genai", "Google ニュース「生成AI」", Genre::Ai, SourceKind::Rss, news_search("生成AI", kJapanese, "7d")},
            {"gn-ai-en", "Google News \"AI model\" (英語圏)", Genre::Ai, SourceKind::Rss, news_search("AI model launch", kEnglish, "7d")},
            {"gizmodo-jp", "GIZMODO JAPAN", Genre::Gadget, SourceKind::Rss, "https://www.gizmodo.jp/index.xml"},
            {"itmedia-mobile", "ITmedia Mobile", Genre::Gadget, SourceKind::Rss, "https://rss.itmedia.co.jp/rss/2.0/mobile.xml"},
            {"the-verge", "The Verge", Genre::Gadget, SourceKind::Rss, "https://www.theverge.com/rss/index.xml"},
            {"gn-gadget", "Google ニュース「ガジェット 新製品」", Genre::Gadget, SourceKind::Rss, news_search("ガジェット 新製品", kJapanese, "7d")},
            {"4gamer", "4Gamer.net", Genre::Game, SourceKind::Rss, "https://www.4gamer.net/rss/index.xml"},
            {"automaton", "AUTOMATON", Genre::Game, SourceKind::Rss, "https://automaton-media.com/feed/"},
            {"gamespark", "Game*Spark", Genre::Game, SourceKind::Rss, "https://www.gamespark.jp/rss/index.rdf"},
            {"animeanime", "アニメ!アニメ!", Genre::Anime, SourceKind::Rss, "https://animeanime.jp/rss/index.rdf"},
            {"comic-natalie", "コミックナタリー", Genre::Manga, SourceKind::Rss, "https://natalie.mu/comic/feed/news"},
            {"narou-daily", "小説家になろう 日間ランキング", Genre::Novel, SourceKind::NarouRanking, "https://api.syosetu.com/novelapi/api/?order=dailypoint"},
            {"narou-weekly", "小説家になろう 週間ランキング", Genre::Novel, SourceKind::NarouRanking, "https://api.syosetu.com/novelapi/api/?order=weeklypoint"},
            {"gn-lightnovel", "Google ニュース「ライトノベル」", Genre::Novel, SourceKind::Rss, news_search("ライトノベル 話題", kJapanese, "7d")},
            {"music-natalie", "音楽ナタリー", Genre::Music, SourceKind::Rss, "https://natalie.mu/music/feed/news"},
            {"yahoo-entertainment", "Yahoo!ニュース エンタメ", Genre::Celebrity, SourceKind::Rss, "https://news.yahoo.co.jp/rss/topics/entertainment.xml"},
            {"owarai-natalie", "お笑いナタリー", Genre::Celebrity, SourceKind::Rss, "https://natalie.mu/owarai/feed/news"},
            {"gn-geino", "Google ニュース「芸能」", Genre::Celebrity, SourceKind::Rss, news_search("芸能 話題", kJapanese, "1d")},
            {"eiga-natalie", "映画ナタリー", Genre::Entertainment, SourceKind::Rss, "https://natalie.mu/eiga/feed/news"},
            {"wwdjapan", "WWDJAPAN", Genre::Fashion, SourceKind::Rss, "https://www.wwdjapan.com/feed"},
            {"elle-jp", "ELLE Japan", Genre::Fashion, SourceKind::Rss, "https://www.elle.com/jp/rss/all.xml/"},
            {"gn-fashion", "Google ニュース「ファッション トレンド」", Genre::Fashion, SourceKind::Rss, news_search("ファッション トレンド", kJapanese, "7d")},
            {"ssnp-beverage", "食品産業新聞 飲料", Genre::Drink, SourceKind::Rss, "https://www.ssnp.co.jp/beverage/feed/"},
            {"gn-drink", "Google ニュース「新商品 飲料」", Genre::Drink, SourceKind::Rss, news_search("新商品 飲料 発売", kJapanese, "7d")},
            {"gn-retort", "Google ニュース「レトルト 新商品」", Genre::PackagedFood, SourceKind::Rss, news_search("レトルト 新商品", kJapanese, "7d")},
            {"gn-frozen", "Google ニュース「冷凍食品 新商品」", Genre::PackagedFood, SourceKind::Rss, news_search("冷凍食品 新商品", kJapanese, "7d")},
            {"gn-instant", "Google ニュース「カップ麺 新商品」", Genre::PackagedFood, SourceKind::Rss, news_search("カップ麺 新商品", kJapanese, "7d")},
            {"ssnp", "食品産業新聞", Genre::Food, SourceKind::Rss, "https://www.ssnp.co.jp/feed/"},
            {"gn-food", "Google ニュース「新商品 食品」", Genre::Food, SourceKind::Rss, news_search("新商品 食品 発売", kJapanese, "7d")},
            {"diamond-rm", "ダイヤモンド・チェーンストアオンライン", Genre::Restaurant, SourceKind::Rss, "https://diamond-rm.net/feed/"},
            {"gn-restaurant", "Google ニュース「飲食店 オープン」", Genre::Restaurant, SourceKind::Rss, news_search("飲食店 新店 オープン", kJapanese, "7d")},
            {"gn-gourmet", "Google ニュース「グルメ トレンド」", Genre::Restaurant, SourceKind::Rss, news_search("グルメ トレンド", kJapanese, "7d")},
            {"netlab", "ねとらぼ", Genre::Meme, SourceKind::Rss, "https://rss.itmedia.co.jp/rss/2.0/netlab.xml"},
            {"knowyourmeme", "Know Your Meme", Genre::Meme, SourceKind::Rss, "https://knowyourmeme.com/memes.rss"},
            {"gn-meme", "Google ニュース「ネットミーム」", Genre::Meme, SourceKind::Rss, news_search("ネットミーム", kJapanese, "7d")},
            {"yahoo-top-picks", "Yahoo!ニュース 主要", Genre::News, SourceKind::Rss, "https://news.yahoo.co.jp/rss/topics/top-picks.xml"},
            {"gn-app", "Google ニュース「アプリ 話題」", Genre::App, SourceKind::Rss, news_search("アプリ 話題", kJapanese, "7d")},
        }},
        {4, {
            {"apple-music-albums-jp", "Apple Music トップアルバム (日本)", Genre::Music, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/music/most-played/50/albums.json"},
            {"apple-music-videos-jp", "Apple Music トップミュージックビデオ (日本)", Genre::Music, SourceKind::AppleTop, "https://rss.marketingtools.apple.com/api/v2/jp/music/most-played/50/music-videos.json"},
            {"barks", "BARKS", Genre::Music, SourceKind::Rss, "https://barks.jp/feed/"},
            {"realsound-music", "Real Sound 音楽", Genre::Music, SourceKind::Rss, "https://realsound.jp/music/feed"},
        }},
    };
}
// clang-format on

} // namespace

const std::vector<DefaultSourceRelease>& default_source_releases() {
    static const std::vector<DefaultSourceRelease> releases = make_releases();
    return releases;
}

int current_defaults_version() {
    return std::ranges::max(default_source_releases(), {}, &DefaultSourceRelease::version).version;
}

} // namespace tendentia::trend
