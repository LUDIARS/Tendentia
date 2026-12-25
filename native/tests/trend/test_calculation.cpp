// Domain: trend-crawler
#include "testing.h"
#include "trend/highlights.h"
#include "trend/interest.h"
#include "trend/movement.h"
#include "trend/trend_key.h"

#include <cmath>
#include <initializer_list>

namespace {

using namespace tendentia::trend;

std::vector<KeyedItem> ranked(std::initializer_list<const char*> titles) {
    std::vector<KeyedItem> items;
    for (const char* title : titles)
        items.push_back({.rank = std::ssize(items) + 1, .title = title, .key = trend_key(title)});
    return items;
}

InterestInput tech_topic() {
    return {.key = "話題",
            .title = "話題",
            .genre = Genre::Tech,
            .rank = 1,
            .items_in_source = 10,
            .movement = MovementStatus::Same,
            .is_cross_hit = false};
}

} // namespace

TENDENTIA_TEST("比較キーは、全角と半角、大小文字、空白と記号の違いを畳む") {
    TENDENTIA_CHECK_TEXT(trend_key("ＡＩ エージェント！"), "aiエージェント");
    TENDENTIA_CHECK_TEXT(trend_key("ai-エージェント"), "aiエージェント");
    TENDENTIA_CHECK_TEXT(trend_key(" 🎮…"), "");
    TENDENTIA_CHECK(trend_key("福の音") != trend_key("福の"));
}

TENDENTIA_TEST("動き: 初回は分からない、前回に無ければ new、あれば順位の差") {
    const RankByKey previous{{"a", 5}, {"b", 2}, {"c", 3}};
    TENDENTIA_CHECK((movement_of(1, "a", nullptr) ==
                     Movement{.status = MovementStatus::Unknown, .delta = std::nullopt}));
    TENDENTIA_CHECK((movement_of(1, "x", &previous) ==
                     Movement{.status = MovementStatus::New, .delta = std::nullopt}));
    TENDENTIA_CHECK(
        (movement_of(1, "a", &previous) == Movement{.status = MovementStatus::Up, .delta = 4}));
    TENDENTIA_CHECK(
        (movement_of(4, "b", &previous) == Movement{.status = MovementStatus::Down, .delta = -2}));
    TENDENTIA_CHECK(
        (movement_of(3, "c", &previous) == Movement{.status = MovementStatus::Same, .delta = 0}));
}

TENDENTIA_TEST("別のサイト 2 つ以上に出た話題だけを、ソースの多い順に返す") {
    const std::vector<CrossHitInput> inputs{
        {.source_id = "g",
         .site = "g.example",
         .name = "G",
         .genre = Genre::General,
         .items = ranked({"見本の花", "見本の空", "X", "Same", "same"})},
        {.source_id = "w",
         .site = "w.example",
         .name = "W",
         .genre = Genre::General,
         .items = ranked({"見本の空", "見本 の 花"})},
        {.source_id = "h",
         .site = "h.example",
         .name = "H",
         .genre = Genre::News,
         .items = ranked({"見本の空", "X", "同じサイトだけ"})},
        {.source_id = "h2",
         .site = "h.example",
         .name = "H2",
         .genre = Genre::Life,
         .items = ranked({"同じサイトだけ"})},
    };
    const std::vector<CrossHit> hits = find_cross_hits(inputs);
    TENDENTIA_CHECK(hits.size() == 2);
    TENDENTIA_CHECK_TEXT(hits.at(0).title, "見本の空");
    TENDENTIA_CHECK(hits.at(0).sources.size() == 3);
    TENDENTIA_CHECK_TEXT(hits.at(1).title, "見本の花");
    TENDENTIA_CHECK(find_cross_hits(inputs, 1).size() == 1);
}

TENDENTIA_TEST("トレンドの強さ: 上位、新登場、複数のサイトでの一致ほど強い") {
    InterestInput input = tech_topic();
    TENDENTIA_CHECK(trend_strength(input) == 1);
    input.rank = 10;
    TENDENTIA_CHECK(trend_strength(input) == 0.5);
    input.movement = MovementStatus::New;
    const double as_new = trend_strength(input);
    input.is_cross_hit = true;
    TENDENTIA_CHECK(trend_strength(input) > as_new);
}

TENDENTIA_TEST("興味: 理由が付き、0 のジャンルも消えず、少ない記録からは学ばない") {
    InterestInput input = tech_topic();
    input.key = "Ｓａｍｐｌｅ 4 の発表"; // 今の作り方と違うキーで保存された行
    input.title = "Ｓａｍｐｌｅ 4 の発表";
    const InterestPrefs none;
    const InterestPrefs keen{.genre_weights = {{Genre::Tech, 2}}, .keywords = {"sample"}};
    const InterestScore boosted = score_interest(input, keen, {});
    TENDENTIA_CHECK(boosted.score > score_interest(input, none, {}).score * 3);
    TENDENTIA_CHECK((boosted.reasons ==
                     std::vector<std::string>{"ジャンルの興味 ×2", "気になる言葉「sample」"}));

    const InterestPrefs zero{.genre_weights = {{Genre::Tech, 0}}, .keywords = {}};
    TENDENTIA_CHECK(score_interest(input, zero, {}).score > 0);

    const ClickStats few{.total = 2, .by_genre = {{"tech", 2}}, .by_key = {}};
    TENDENTIA_CHECK(score_interest(input, none, few).reasons.empty());
    const ClickStats enough{.total = 4, .by_genre = {{"tech", 4}}, .by_key = {{input.key, 1}}};
    TENDENTIA_CHECK((score_interest(input, none, enough).reasons ==
                     std::vector<std::string>{"よく開くジャンル", "開いたことがある話題"}));
}

TENDENTIA_TEST("興味を 0〜1 に並べ直す。全部同じなら真ん中") {
    TENDENTIA_CHECK(normalize_scores({}).empty());
    TENDENTIA_CHECK((normalize_scores(std::vector<double>{1, 1}) == std::vector<double>{0.5, 0.5}));
    const std::vector<double> spread = normalize_scores(std::vector<double>{0.5, 1, 4});
    TENDENTIA_CHECK(spread.at(0) == 0 && spread.at(2) == 1);
    TENDENTIA_CHECK(std::abs(spread.at(1) - 1.0 / 3) < 1e-12);
}
