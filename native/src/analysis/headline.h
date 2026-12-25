// Domain: trend-analysis
#pragma once
// 見出しから、話題の名前になりそうな言葉を取り出す。形態素解析は使わず、字の種類の続きで切る
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::analysis {

using WordSet = std::set<std::string, std::less<>>;

struct Headline {
    std::string text;                     // 終わりの媒体名を除いたもの
    std::optional<std::string> publisher; // "見出し - 媒体名" の媒体名
};
[[nodiscard]] Headline split_publisher(std::string_view title);

struct Term {
    std::string text; // 画面に出す形
    std::string key;  // 比べる形 (trend::trend_key)
};
// 漢字・カタカナ・英数字の続き。短すぎるもの、数字で始まるもの、どの見出しにも出る言葉は入れない
[[nodiscard]] std::vector<Term> terms_in(std::string_view headline);

// 話題の名前と、見出しの中での探し方。短い名前は、見出しの一部とは合わせない
class TopicName {
public:
    explicit TopicName(std::string key);
    [[nodiscard]] const std::string& key() const { return key_; }

private:
    friend class HeadlineText;
    enum class Match : std::uint8_t { Whole, Words, Part };
    std::string key_;
    Match match_ = Match::Whole;
};

// 見出しに話題の名前が出ているかを調べる。英数字だけの名前は、語の途中とは合わせない
//   ("ai" は "rail" に合わない。"onepiece" は "ONE PIECE" に合う)
class HeadlineText {
public:
    explicit HeadlineText(std::string_view headline);
    [[nodiscard]] bool has(const TopicName& name) const;

private:
    std::string key_;
    WordSet phrases_; // 続いた英数字の語をつないだもの
};

} // namespace tendentia::analysis
