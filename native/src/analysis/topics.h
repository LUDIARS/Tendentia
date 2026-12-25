// Domain: trend-analysis
#pragma once
// その日の一覧を「同じことを指すまとまり」= 話題にする。DB は知らない
//   名前が並ぶ取得元 (Google トレンド、Wikipedia、Apple など) の題名はそのまま話題になり、
//   見出しだけの取得元からは、3 つ以上の別の媒体に出た言葉を話題にする
#include "analysis/headline.h"
#include "trend/types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::analysis {

struct ListedEntry {
    std::string source_id;
    std::string site; // 同じ媒体の分類違いを、別に数えないため
    trend::Genre genre = trend::Genre::General;
    bool is_name = false; // 題名そのものが話題の名前 (名前が並ぶ取得元)
    std::int64_t rank = 0;
    std::string title;
    std::optional<double> amount; // 閲覧数、検索数の目安、点数。名前が並ぶ取得元だけ
};

struct Topic {
    std::string key;
    std::string title;
    trend::Genre genre = trend::Genre::General;
    std::int64_t best_rank = 0;
    std::size_t site_count = 0;
    std::set<std::string> source_ids;
    std::map<std::string, double> amounts; // 取得元ごと
};

inline constexpr std::size_t kMinSitesForTerm = 3;

// "1,234 閲覧"、"20万+ 検索" の最初の数
[[nodiscard]] std::optional<double> amount_in(std::string_view metric);

// その日の一覧。話題を取り出すのと、前の日の話題がまだあるかを調べるのに使う
class ListedDay {
public:
    ListedDay(std::span<const ListedEntry> entries, WordSet common_words);

    [[nodiscard]] std::vector<Topic> topics() const; // 名前の順
    [[nodiscard]] bool has_topic(const TopicName& name) const;

private:
    struct Line {
        ListedEntry entry;
        std::string key; // 題名の全部のキー
        HeadlineText text;
    };

    [[nodiscard]] std::map<std::string, std::string, std::less<>> names() const;
    void add_terms(std::map<std::string, std::string, std::less<>>& names) const;
    [[nodiscard]] std::set<std::string_view> sites_with(const TopicName& name) const;
    [[nodiscard]] Topic topic_of(const TopicName& name, const std::string& title) const;

    std::vector<Line> lines_;
    WordSet common_words_; // 検索の言葉など、いつも出るもの
};

} // namespace tendentia::analysis
