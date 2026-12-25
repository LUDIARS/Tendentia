// Domain: trend-analysis
// golden/reports は作り話の報告。golden/expected は、移植元のスクリプト (このリポには無い) が
// それを集計した結果で、グラフの説明のコマンド名だけを C++ 版に直してある
#include "golden.h"
#include "morning/commands.h"
#include "morning/continuity.h"
#include "morning/daily_report.h"
#include "morning/evidence_sites.h"
#include "morning/next_day.h"
#include "morning/report_schedule.h"
#include "morning/report_terms.h"
#include "support/file_text.h"
#include "support/path_text.h"
#include "testing.h"

#include <portus/json.hpp>

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::morning;

std::string failure_of(const std::filesystem::path& reports, const std::filesystem::path& out) {
    const std::string from = support::utf8_from_path(reports);
    const std::string to = support::utf8_from_path(out);
    const std::array<std::string_view, 4> arguments{"--reports", from, "--out", to};
    const auto done = run_morning_command("morning-summary", arguments, {}, {});
    return done ? std::string() : done.error().message;
}

std::string parse_failure(std::string_view text) {
    const auto report = parse_report(text, "a.md");
    return report ? std::string() : report.error().message;
}

TopicEntry entry_of(std::string date, std::string genre, std::string topic,
                    std::string attention = "") {
    TopicEntry entry;
    entry.key = date + "#" + genre;
    entry.date = std::move(date);
    entry.genre = std::move(genre);
    entry.terms = extract_terms(topic, attention);
    entry.topic = std::move(topic);
    entry.attention = std::move(attention);
    return entry;
}

constexpr std::string_view kReport = "# 話題 2026-12-16\n\n## 1. 音楽\n- 話題: 新しい歌\n";

} // namespace

TENDENTIA_TEST("移植元と、1 バイトも違わない集計を書く") {
    const testing::TempFolder folder;
    const std::filesystem::path golden = testing::golden_path("morning/golden");
    TENDENTIA_CHECK_TEXT(failure_of(golden / "reports", folder.path() / "out"), "");
    for (const char* name : {"trend-summary.json", "doc-sections.json"}) {
        const auto actual = support::read_file(folder.path() / "out" / name);
        const auto expected = support::read_file(golden / "expected" / name);
        TENDENTIA_CHECK(actual && expected);
        if (!actual || !expected) continue;
        TENDENTIA_CHECK_TEXT(
            testing::first_difference(portus::Json::parse(*actual), portus::Json::parse(*expected)),
            "");
        TENDENTIA_CHECK(*actual == *expected);
    }
}

TENDENTIA_TEST("報告が無いか、日付がファイル名と違えば、何も書かない") {
    const testing::TempFolder folder;
    const std::filesystem::path out = folder.path() / "out";
    TENDENTIA_CHECK(failure_of(folder.path(), out).contains("見つかりません"));
    TENDENTIA_CHECK(support::replace_file(folder.path() / "2026-12-17.md", kReport));
    TENDENTIA_CHECK(failure_of(folder.path(), out).contains("2026-12-16"));
    TENDENTIA_CHECK(!std::filesystem::exists(out));
}

TENDENTIA_TEST("読めない行は、捨てずに場所を伝えて失敗する") {
    TENDENTIA_CHECK_TEXT(parse_failure(kReport), "");
    TENDENTIA_CHECK(parse_failure("# 話題 2026-12-16\nなぞの行\n").starts_with("a.md:2:"));
    TENDENTIA_CHECK(parse_failure(std::string(kReport) + "なぞの行\n").starts_with("a.md:5:"));
    TENDENTIA_CHECK(!parse_failure("# 話題 2026-12-16\n").empty());
    // 話題と未取得は、どちらか一方だけ
    TENDENTIA_CHECK(!parse_failure(std::string(kReport) + "- 未取得: なし\n").empty());
}

TENDENTIA_TEST("予定は、近い側の年に置き、反応の数のある文は出さない") {
    const TopicEntry entry = entry_of("2026-12-20", "音楽", "公演",
                                      "1月5日に始まる。12月1日に終わった。12月24日にいいね。");
    const std::vector<ScheduledEvent> events = scheduled_events(entry);
    TENDENTIA_CHECK(events.size() == 1);
    if (events.empty()) return;
    TENDENTIA_CHECK_TEXT(events[0].date, "2027-01-05");
    TENDENTIA_CHECK_TEXT(events[0].text, "公演: 1月5日に始まる。");
}

TENDENTIA_TEST("暦に無い日付は、予定にしない") {
    TENDENTIA_CHECK(scheduled_events(entry_of("2027-01-20", "音楽", "2月30日と13月1日")).empty());
}

TENDENTIA_TEST("名前が 1 つか、ほかの語が 2 つ重なれば、同じ話題とみなす") {
    const Terms name = extract_terms("「青い灯台」が発売", "");
    TENDENTIA_CHECK(shared_terms(name, extract_terms("人気の『青い灯台』", "")).size() == 1);
    const Terms words = extract_terms("年末商戦のクリスマス", "");
    TENDENTIA_CHECK(shared_terms(words, extract_terms("クリスマスの音楽", "")).empty());
    TENDENTIA_CHECK(shared_terms(words, extract_terms("クリスマスと年末商戦", "")).size() == 2);
}

TENDENTIA_TEST("毎週同じ曜日に出る語から、次の日を求める") {
    const std::vector<TopicEntry> entries{entry_of("2026-12-02", "ゲーム", "「水曜特集」"),
                                          entry_of("2026-12-09", "ゲーム", "「水曜特集」"),
                                          entry_of("2026-12-10", "ゲーム", "「一度だけ」")};
    const std::vector<WeeklyWord> weekly = weekly_words(entries, "2026-12-16");
    TENDENTIA_CHECK(weekly.size() == 1);
    if (weekly.empty()) return;
    TENDENTIA_CHECK_TEXT(weekly[0].weekday, "水");
    TENDENTIA_CHECK_TEXT(weekly[0].next_date, "2026-12-23");
}

TENDENTIA_TEST("X の投稿の URL とアカウント名を取り除く") {
    TENDENTIA_CHECK_TEXT(without_personal("歌 https://Mobile.X.com/a/1  と ＠sample_1 の声"),
                         "歌 と の声");
    TENDENTIA_CHECK_TEXT(without_personal("https://netflix.com/x と a@b"),
                         "https://netflix.com/x と a@b");
    TENDENTIA_CHECK(has_personal("@sample"));
    TENDENTIA_CHECK(!has_personal("https://a.b.x.com/1 5@2"));
}
