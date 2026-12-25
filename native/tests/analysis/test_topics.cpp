// Domain: trend-analysis
#include "analysis/topics.h"
#include "testing.h"

#include <algorithm>

namespace {

using namespace tendentia::analysis;
using tendentia::trend::Genre;

std::string joined(const std::vector<Term>& terms) {
    std::string text;
    for (const Term& term : terms) text += (text.empty() ? "" : " ") + term.text;
    return text;
}

bool has(const char* headline, const char* key) {
    return HeadlineText(headline).has(TopicName(key));
}

ListedEntry headline(const char* site, const char* title, std::int64_t rank = 5) {
    return {.source_id = site,
            .site = site,
            .genre = Genre::News,
            .rank = rank,
            .title = title,
            .amount = std::nullopt};
}

ListedEntry name(const char* source, const char* title, std::int64_t rank, double amount) {
    return {.source_id = source,
            .site = source,
            .genre = Genre::General,
            .is_name = true,
            .rank = rank,
            .title = title,
            .amount = amount};
}

std::string keys_of(const std::vector<Topic>& topics) {
    std::string text;
    for (const Topic& topic : topics) text += (text.empty() ? "" : " ") + topic.key;
    return text;
}

} // namespace

TENDENTIA_TEST("見出し: 終わりの媒体名を分け、言葉を字の種類の続きで取り出す") {
    const Headline split = split_publisher("架空の星座、30 年ぶりに観測 - 架空新聞");
    TENDENTIA_CHECK_TEXT(split.text, "架空の星座、30 年ぶりに観測");
    TENDENTIA_CHECK_TEXT(split.publisher.value_or(""), "架空新聞");
    TENDENTIA_CHECK(!split_publisher("区切りの無い見出し").publisher);
    TENDENTIA_CHECK_TEXT(joined(terms_in("ナゾノ山でＨｏｓｈｉロボが発売、2026年の話題")),
                         "ナゾノ山 Hoshiロボ");
    TENDENTIA_CHECK_TEXT(joined(terms_in("The new AI for you")), "");
}

TENDENTIA_TEST("見出し: 英数字の名前は語の途中と合わせず、短い名前は一部として探さない") {
    TENDENTIA_CHECK(has("新作 STAR BOAT の予告", "starboat"));
    TENDENTIA_CHECK(!has("Restart boating", "star"));
    TENDENTIA_CHECK(has("星空観測会が満員", "星空観測"));
    TENDENTIA_CHECK(has("星空の話", "星空"));
    TENDENTIA_CHECK(!has("花が咲いた", "花"));
    TENDENTIA_CHECK(has("花", "花"));
}

TENDENTIA_TEST("値: 表示の文字列から数を読む") {
    TENDENTIA_CHECK(amount_in("1,234 閲覧") == 1234);
    TENDENTIA_CHECK(amount_in("20万+ 検索") == 200'000);
    TENDENTIA_CHECK(amount_in("日間 5,678 pt") == 5678);
    TENDENTIA_CHECK(!amount_in("なし"));
}

TENDENTIA_TEST("話題: 名前の一覧はそのまま、見出しの言葉は 3 つの媒体に出たときだけ話題になる") {
    const std::vector<ListedEntry> entries{
        name("trends", "星空ロボ", 2, 5000),
        name("wiki", "星空ロボ", 7, 900),
        headline("a", "星空ロボの続編が決まる", 1),
        headline("a", "架空町長が辞意"),
        headline("b", "架空町長、会見へ"),
        headline("c", "速報: 架空町長の会見"),
        headline("d", "架空町の祭り"),
        headline("a", "海辺カフェ特集"),
        headline("a2", "海辺カフェの新店"),
        headline("a", "定番検索が伸びる"),
        headline("b", "定番検索の中身"),
        headline("c", "定番検索を試す"),
    };
    const ListedDay day(entries, {"定番検索"});
    const std::vector<Topic> topics = day.topics();
    TENDENTIA_CHECK_TEXT(keys_of(topics), "星空ロボ 架空町長");
    const Topic& robot = topics[0];
    TENDENTIA_CHECK(robot.site_count == 3 && robot.best_rank == 1 && robot.genre == Genre::News);
    TENDENTIA_CHECK(robot.amounts.size() == 2 && robot.amounts.at("trends") == 5000);
    TENDENTIA_CHECK(topics[1].site_count == 3);
    TENDENTIA_CHECK(day.has_topic(TopicName("海辺カフェ")));
    TENDENTIA_CHECK(!day.has_topic(TopicName("無い話題")));
}

TENDENTIA_TEST("話題: 長い言葉とほとんど同じ所に出る短い言葉は、長いほうにまとめる") {
    const std::vector<ListedEntry> entries{
        headline("a", "星空太郎が優勝"), headline("b", "星空太郎に賞"),
        headline("c", "快挙の星空太郎"), headline("d", "星空、引退か")};
    TENDENTIA_CHECK_TEXT(keys_of(ListedDay(entries, {}).topics()), "星空太郎");
}
