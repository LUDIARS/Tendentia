// Domain: trend-analysis
#include "morning/commands.h"
#include "morning/daily_report.h"
#include "store/database.h"
#include "support/file_text.h"
#include "support/path_text.h"
#include "support/utc_time.h"
#include "testing.h"
#include "trend/crawler_config.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::morning;
using namespace std::chrono_literals;

// 日本時間の 2026-12-16 06:30
constexpr support::UtcTime kNow =
    std::chrono::sys_days{std::chrono::year{2026} / 12 / 15} + 21h + 30min;

class CrawledFolder {
public:
    CrawledFolder() : database_(store::open_database(folder_.path())) {
        trend::CrawlerConfig config = trend::default_crawler_config();
        config.sources = {{.id = "a",
                           .name = "あ新聞",
                           .genre = trend::Genre::Music,
                           .url = "https://a.example/r"},
                          {.id = "b",
                           .name = "い新聞",
                           .genre = trend::Genre::Music,
                           .url = "https://b.example/r"},
                          {.id = "c",
                           .name = "う新聞",
                           .genre = trend::Genre::Game,
                           .url = "https://c.example/r"},
                          {.id = "d",
                           .name = "掲示板",
                           .genre = trend::Genre::Anime,
                           .url = "https://www.reddit.com/r/x/.rss"}};
        trend_store::save_crawler_config(database_, config);
    }
    void crawl(support::UtcTime at, const char* source_id, const std::vector<std::string>& titles) {
        trend_store::SnapshotRecord record{.source_id = source_id,
                                           .genre = trend::Genre::Music,
                                           .fetched_at = support::iso_text(at),
                                           .items = {},
                                           .error = std::nullopt};
        for (const std::string& title : titles) {
            record.items.push_back({.rank = std::ssize(record.items) + 1,
                                    .title = title,
                                    .subtitle = std::nullopt,
                                    .url = "https://" + std::string(source_id) + ".example/1",
                                    .metric = std::nullopt});
        }
        trend_store::record_snapshot(database_, record);
    }
    // 成功なら標準出力の文、失敗なら理由
    [[nodiscard]] std::string run(support::UtcTime now) const {
        const std::string reports = support::utf8_from_path(folder_.path());
        const std::vector<std::string_view> arguments{"--reports", reports};
        const auto done = run_morning_command("morning-report", arguments, folder_.path(), now);
        return done ? *done : done.error().message;
    }
    [[nodiscard]] std::filesystem::path report() const { return folder_.path() / "2026-12-16.md"; }

private:
    testing::TempFolder folder_;
    lapilli::sqlite::Database database_;
};

const ReportEntry* entry_of(const DailyReport& report, std::string_view genre) {
    const auto found = std::ranges::find(report.entries, genre, &ReportEntry::genre);
    return found == report.entries.end() ? nullptr : &*found;
}

} // namespace

TENDENTIA_TEST("前の日の 7 時から後に出た話題を、分野ごとに 1 つ書く") {
    CrawledFolder folder;
    for (const char* id : {"a", "b", "c", "d"}) folder.crawl(kNow - 30h, id, {"いつもの話"});
    folder.crawl(kNow - 1h, "a", {"いつもの話", "順位の高い歌", "二つの新聞の歌"});
    folder.crawl(kNow - 1h, "b", {"いつもの話", "二つの新聞の歌"});
    folder.crawl(kNow - 1h, "c", {"二つの新聞の歌", "@someone の実況", "新しい遊び"});
    folder.crawl(kNow - 1h, "d", {"個人の投稿の題"});
    TENDENTIA_CHECK_TEXT(folder.run(kNow), "morning-report: 2026-12-16.md を書きました\n");

    const std::string text = support::read_file(folder.report()).value_or("");
    TENDENTIA_CHECK(!text.contains("someone") && !text.contains("個人の投稿"));
    TENDENTIA_CHECK(text.contains("- 調べた時間の範囲: 2026-12-15 07:00 〜 2026-12-16 05:30"));
    TENDENTIA_CHECK(text.contains("- 話題の件数: 2件"));
    const auto report = parse_report(text, "2026-12-16.md");
    TENDENTIA_CHECK(report && report->date == "2026-12-16" && report->entries.size() == 24);
    TENDENTIA_CHECK(text.contains("\n## 1. 総合\n")); // 今までの報告と同じ分野の名前
    if (!report) return;
    const ReportEntry* const music = entry_of(*report, "音楽");
    const ReportEntry* const game = entry_of(*report, "ゲーム");
    const ReportEntry* const anime = entry_of(*report, "アニメ");
    TENDENTIA_CHECK(music != nullptr && game != nullptr && anime != nullptr);
    if (music == nullptr || game == nullptr || anime == nullptr) return;
    // ゲームが先に並ぶので、二つの新聞の歌はゲームに載り、音楽は次の話題になる
    TENDENTIA_CHECK_TEXT(game->topic.value_or(""), "二つの新聞の歌");
    TENDENTIA_CHECK_TEXT(game->attention.value_or(""),
                         "12/16 05:30 に初めて一覧に出た。3 サイトに出ている。う新聞 の 1 位。");
    TENDENTIA_CHECK_TEXT(music->topic.value_or(""), "順位の高い歌");
    TENDENTIA_CHECK(game->sources.size() == 1 && game->sources[0].is_evidence);
    TENDENTIA_CHECK(!anime->topic && anime->missing_reason);

    TENDENTIA_CHECK(folder.run(kNow).contains("もうある")); // 人が直した報告を上書きしない
}

TENDENTIA_TEST("巡回が止まっていれば、古い話題で報告を作らない") {
    CrawledFolder folder;
    TENDENTIA_CHECK(folder.run(kNow).contains("巡回の記録が無い"));
    folder.crawl(kNow - 26h, "a", {"古い話"});
    folder.crawl(kNow - 25h, "a", {"新しかった話"});
    TENDENTIA_CHECK(folder.run(kNow).contains("巡回の記録が無い"));
    TENDENTIA_CHECK(!std::filesystem::exists(folder.report()));
}

TENDENTIA_TEST("初めての巡回では、新しく出た話題とは言わない") {
    CrawledFolder folder;
    folder.crawl(kNow - 1h, "a", {"いつからあるか分からない話"});
    TENDENTIA_CHECK(folder.run(kNow).contains("書きました"));
    const std::string text = support::read_file(folder.report()).value_or("");
    TENDENTIA_CHECK(text.contains("- 話題の件数: 0件"));
}
