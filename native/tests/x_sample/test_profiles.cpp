// Domain: trend-analysis
// プロフィールは、どれもテストのために作ったもの
#include "testing.h"
#include "x_sample/profile_words.h"
#include "x_sample/tally.h"

#include <array>
#include <string>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::x_sample;
using audience::AgeBand;

std::string read(std::string_view profile) {
    const Declared declared = read_profile(profile, 2026);
    std::string text =
        declared.age ? std::to_string((static_cast<int>(*declared.age) + 1) * 10) : "-";
    for (const Group group : all_groups())
        if (declared.groups.test(static_cast<std::size_t>(group)))
            text += " " + std::string(group_label(group));
    return text;
}

} // namespace

TENDENTIA_TEST("プロフィール: 本人が書いた年代を読む") {
    TENDENTIA_CHECK_TEXT(read("２０代 / 会社員"), "20 会社や役所で働く人");
    TENDENTIA_CHECK_TEXT(read("都内のJK2 部活がんばる"), "-"); // jk2 は、決めた言葉と違う
    TENDENTIA_CHECK_TEXT(read("fjk|音楽"), "10 学生");
    TENDENTIA_CHECK_TEXT(read("高校生です。絵師"), "10 学生 絵や音楽や文章を作る人");
    TENDENTIA_CHECK_TEXT(read("34歳、ゲーム好き"), "30 ゲームをする人");
    TENDENTIA_CHECK_TEXT(read("1968年生まれ"), "50");
    TENDENTIA_CHECK_TEXT(read("2008生まれ"), "10");
    TENDENTIA_CHECK_TEXT(read("大学生"), "- 学生"); // 10代か20代か分からない
    TENDENTIA_CHECK_TEXT(read("2児の母・主婦"), "- 家事や子育てが中心の人");
}

TENDENTIA_TEST("プロフィール: 本人のことではない年代と、決められない年代は読まない") {
    for (const char* profile :
         {"20代の娘がいます", "20代以上の方だけ", "10代〜20代向け", "高校生の母", "元高校生",
          "学生時代は野球", "永遠の17歳", "3歳と5歳", "85歳", "創業50年", "2026年", "20代、30代",
          "会社員の妻", "120代", "18歳未満お断り", "hijkl", ""})
        TENDENTIA_CHECK_TEXT(read(profile), "-");
}

TENDENTIA_TEST("標本: 同じ人は 1 回だけ数え、保存する形に名前もプロフィールも残らない") {
    const std::vector<SampledPost> posts{{.author = "111", .profile = "20代 ゲーマー"},
                                         {.author = "222", .profile = "ねこ"},
                                         {.author = "111", .profile = "20代 ゲーマー"},
                                         {.author = "111", .profile = "20代 ゲーマー"}};
    Tally tally = tally_of(posts, 2026);
    TENDENTIA_CHECK(tally.authors.posts == 4 && tally.authors.authors == 2 &&
                    tally.authors.same_author_pairs == 3);
    TENDENTIA_CHECK(tally.ages == audience::AgeCounts({0, 1, 0, 0, 0, 0, 0}));
    TENDENTIA_CHECK(tally.group(Group::Gamer).members == 1 &&
                    tally.group(Group::Gamer).profiles == 2);
    const std::string written = to_json(tally).dump();
    TENDENTIA_CHECK_TEXT(written,
                         R"({"posts":4,"authors":2,"sameAuthorPairs":3,"ages":[0,1,0,0,0,0,0],)"
                         R"("groups":[0,0,0,0,1]})");
    tally.add(tally_from_json(portus::Json::parse(written)));
    TENDENTIA_CHECK(tally.authors.posts == 8 && tally.ages.at(1) == 2 && tally.groups.at(4) == 2);
}
