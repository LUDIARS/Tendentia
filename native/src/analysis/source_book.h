// Domain: trend-analysis
#pragma once
// 取得元ごとの読み方。題名が話題の名前なのか見出しなのか、どの媒体の記事なのか
#include "analysis/headline.h"
#include "trend/crawler_config.h"

#include <map>
#include <string>

namespace tendentia::analysis {

struct SourceFacts {
    std::string site; // 比べるための媒体の名前
    std::string name; // 画面に出す名前
    bool is_name = false;
    bool is_news_search = false; // 媒体が 1 件ごとに違い、題名の終わりに書いてある
    bool is_user_posts = false;  // 題名を書いたのが個人 (Reddit など)。証拠に使わない
};

struct PlacedHeadline {
    std::string text; // 媒体名を除いた見出し
    std::string site;
    std::string site_name;
};
[[nodiscard]] PlacedHeadline place_headline(std::string_view title, const SourceFacts& facts);

class SourceBook {
public:
    explicit SourceBook(const trend::CrawlerConfig& config);

    // 設定から消えた取得元は、見出しとして扱う
    [[nodiscard]] SourceFacts facts(const std::string& source_id) const;
    // 取得元の名前に書いてある検索の言葉。その取得元のどの見出しにも出る
    [[nodiscard]] const WordSet& search_words() const { return search_words_; }

private:
    std::map<std::string, SourceFacts> facts_;
    WordSet search_words_;
};

} // namespace tendentia::analysis
