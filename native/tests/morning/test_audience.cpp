// Domain: trend-analysis
#include "morning/audience_transition.h"
#include "morning/commands.h"
#include "support/file_text.h"
#include "support/path_text.h"
#include "testing.h"

#include <portus/json.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::morning;
using portus::Json;

constexpr std::string_view kTopics = R"json({
  "topics": [["灯台の公開", "灯台が見学できるようになったこと"], ["灯台", "灯台が見学できるようになったこと"],
             ["値上げ", "物の値段が上がったこと"], ["新作の歌", "新しい歌が出たこと"], ["番号", "0123456789"]],
  "notes": [{"date": "2026-12-16", "audience": "youth", "topicPrefix": "値", "text": "前の日とは別の話。"}]
})json";

std::string audience_file(std::string_view date, std::string_view items) {
    const std::string day(date);
    return R"({"windowStart":")" + day + R"(T00:00:00+09:00","windowEnd":")" + day +
           R"(T09:00:00+09:00","items":[)" + std::string(items) + "]}";
}

// 朝の報告と、前日と当日の一覧を置いたフォルダ
class CompareFolder {
public:
    explicit CompareFolder(std::string_view today) {
        std::filesystem::create_directories(folder_.path() / "audience-x");
        write("topics.json", kTopics);
        write("2026-12-16.md", "# Tendentia 2026-12-16\n- 話題: 新作の歌\n");
        write("audience-x/2026-12-16.json", audience_file("2026-12-16", today));
    }
    void write(std::string_view name, std::string_view text) const {
        TENDENTIA_CHECK(
            support::replace_file(folder_.path() / support::path_from_utf8(name), text));
    }
    // 成功なら標準出力の文、失敗なら理由
    [[nodiscard]] std::string run() const {
        const std::string root = support::utf8_from_path(folder_.path());
        const std::string topics = support::utf8_from_path(folder_.path() / "topics.json");
        const std::vector<std::string_view> arguments{"--root",     root,       "--date",
                                                      "2026-12-16", "--topics", topics};
        const auto done = run_morning_command("audience-compare", arguments, {}, {});
        return done ? *done : done.error().message;
    }
    [[nodiscard]] std::filesystem::path output() const {
        return folder_.path() / "audience-x" / "transition-2026-12-16.json";
    }

private:
    testing::TempFolder folder_;
};

constexpr std::string_view kToday = R"({"audience":"youth","topic":"灯台"},
    {"audience":"youth","topic":"値上げ"},{"audience":"game","topic":"新作の歌"})";

} // namespace

TENDENTIA_TEST("続いた、新しい、別の系列にある、を分けて書き出す") {
    const CompareFolder folder(kToday);
    folder.write("audience-x/2026-12-15.json",
                 audience_file("2026-12-15", R"({"audience":"youth","topic":"灯台の公開"},
                                               {"audience":"senior","topic":"値上げ"})"));
    TENDENTIA_CHECK_TEXT(folder.run(),
                         "4 continued=1 new=1 dropped=1 different-series=1 unknown=0\n");
    const auto text = support::read_file(folder.output());
    TENDENTIA_CHECK(text.has_value());
    if (!text) return;
    const Json written = Json::parse(*text);
    const Json::Array& items = written.at("items").items();
    TENDENTIA_CHECK(items.size() == 4);
    if (items.size() != 4) return;
    TENDENTIA_CHECK_TEXT(items[0].at("note").as_string(),
                         "2026-12-15の「灯台の公開」と2026-12-16の「灯台」は同じ話題。");
    TENDENTIA_CHECK_TEXT(items[1].at("note").as_string(),
                         "2026-12-15のこの層の一覧だけに掲載。"); // 注意は youth だけ
    TENDENTIA_CHECK_TEXT(items[2].at("note").as_string(),
                         "2026-12-16のこの層の一覧だけに掲載。前の日とは別の話。");
    TENDENTIA_CHECK_TEXT(
        written.at("comparedFiles").dump(),
        R"(["audience-x/2026-12-15.json","audience-x/2026-12-16.json","2026-12-16.md"])");
    TENDENTIA_CHECK(folder.run().contains("もうある")); // 前の結果に重ねて書かない
}

TENDENTIA_TEST("前日の一覧が無ければ、分からないとする") {
    const CompareFolder folder(kToday);
    TENDENTIA_CHECK_TEXT(folder.run(),
                         "3 continued=0 new=0 dropped=0 different-series=1 unknown=2\n");
}

TENDENTIA_TEST("照合していない見出しと、出してはいけない文字は止める") {
    const CompareFolder unknown(R"({"audience":"youth","topic":"まだ見ていない"})");
    TENDENTIA_CHECK(unknown.run().contains("照合していない"));
    TENDENTIA_CHECK(!unknown.run().contains("まだ見ていない")); // 見出しそのものは出さない
    const CompareFolder twice(
        R"({"audience":"youth","topic":"灯台"},{"audience":"youth","topic":"灯台の公開"})");
    TENDENTIA_CHECK(twice.run().contains("2 つ目"));
    const CompareFolder unsafe(R"({"audience":"youth","topic":"番号"})");
    TENDENTIA_CHECK(unsafe.run().contains("出してはいけない"));
    TENDENTIA_CHECK(!std::filesystem::exists(unsafe.output()));
}

TENDENTIA_TEST("アカウント名、URL、長い番号、反応の数を見つける") {
    for (const char* text : {"@a", "＠a", "HTTPS://e.com", "X.com", "0123456789", "いいね 3"})
        TENDENTIA_CHECK(has_unsafe_text(text));
    TENDENTIA_CHECK(!has_unsafe_text("2026-12-16 の 123456789 件"));
}
