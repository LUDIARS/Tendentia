// Domain: trend-analysis
#include "analysis/cause.h"
#include "analysis/daily_run.h"
#include "analysis/outlook.h"
#include "analysis/private_text.h"
#include "store/database.h"
#include "testing.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <chrono>
#include <string>
#include <utility>

namespace {

using namespace std::chrono_literals;
using namespace tendentia::analysis;
namespace store = tendentia::trend_store;
namespace support = tendentia::support;
namespace trend = tendentia::trend;

const support::UtcTime kStart = start_of(day_from_text("2026-12-18").value());

Mention mention(std::chrono::hours after, const char* site, const char* text) {
    return {.text = text, .site = site, .site_name = site, .at = kStart + after};
}

std::string labels(const Cause& cause) {
    std::string text;
    for (const TriggerHint& hint : cause.triggers)
        text += std::string(trigger_label(hint.trigger)) + std::to_string(hint.site_count) + " ";
    return text;
}

} // namespace

TENDENTIA_TEST("個人の印: アカウント名、X の URL、長い引用を見つけ、ふつうの見出しは通す") {
    for (const char* text :
         {"詳しくは @someone へ", "＠Ｓｏｍｅｏｎｅ さん", "https://x.com/a/status/1", "x.com/a",
          "twitter.com/a", "pic.twitter.com/abc"}) {
        TENDENTIA_CHECK(has_personal_mark(text));
    }
    std::string quote = "町長「";
    for (int i = 0; i < 41; ++i) quote += "あ";
    TENDENTIA_CHECK(has_personal_mark(quote + "」"));
    for (const char* text : {"「星空ロボ」続編が決定", "netflix.com で配信", "5 @ 100 円"})
        TENDENTIA_CHECK(!has_personal_mark(text));
}

TENDENTIA_TEST("きっかけ: 媒体が増え始めた所を始まりとし、その前後の見出しだけを証拠にする") {
    const std::vector<Mention> mentions{
        mention(10h, "a", "星空ロボの思い出"),
        mention(60h, "b", "星空ロボ、続編を発表"),
        mention(61h, "c", "星空ロボ続編の発表に反響"),
        mention(66h, "d", "星空ロボ続編、来年発売"),
        mention(67h, "e", "星空ロボ続編が発表、発売は来年"),
        mention(67h, "e", "星空ロボ続編が発表、発売は来年"),
        mention(68h, "f", "星空ロボとは何か"),
        mention(120h, "g", "星空ロボのグッズ"),
    };
    const Cause cause = find_cause(mentions, kStart).value();
    TENDENTIA_CHECK(cause.started_at == kStart + 60h && cause.is_start_known);
    TENDENTIA_CHECK(cause.evidence.size() == 3 && cause.evidence.front().site == "b");
    TENDENTIA_CHECK_TEXT(labels(cause), "発表2 ");
}

TENDENTIA_TEST("きっかけ: 見た期間の初めから出ていれば、始まりは分からないとする") {
    const std::vector<Mention> mentions{mention(1h, "a", "星空ロボ"),
                                        mention(2h, "b", "星空ロボの話")};
    TENDENTIA_CHECK(!find_cause(mentions, kStart)->is_start_known);
}

TENDENTIA_TEST("きっかけ: 証拠の媒体が 2 つ無ければ、理由は出さない") {
    const std::vector<Mention> alone{mention(50h, "a", "星空ロボ発売"),
                                     mention(51h, "a", "星空ロボ発表")};
    TENDENTIA_CHECK(!find_cause(alone, kStart));
    TENDENTIA_CHECK(!find_cause({}, kStart));
}

TENDENTIA_TEST("きっかけ: 毎朝の解析で記録し、個人の書いた題名と名前の入った見出しは残さない") {
    const tendentia::testing::TempFolder folder;
    lapilli::sqlite::Database trends = tendentia::store::open_database(folder.path());
    lapilli::sqlite::Database analysis = open_analysis_database(folder.path());
    trend::CrawlerConfig config;
    for (const char* id : {"a", "b", "c", "d"}) {
        config.sources.push_back({.id = id,
                                  .name = std::string("媒体") + id,
                                  .url = "https://" + std::string(id) + ".example/"});
    }
    config.sources.push_back(
        {.id = "reddit", .name = "Reddit", .url = "https://www.reddit.com/r/x/.rss"});
    store::save_crawler_config(trends, config);
    const auto crawl = [&](support::UtcTime at, const char* source_id,
                           std::vector<std::string> titles) {
        store::SnapshotRecord record{.source_id = source_id,
                                     .genre = trend::Genre::Game,
                                     .fetched_at = support::iso_text(at),
                                     .items = {},
                                     .error = std::nullopt};
        for (std::string& title : titles) {
            record.items.push_back({.rank = std::ssize(record.items) + 1,
                                    .title = std::move(title),
                                    .subtitle = std::nullopt,
                                    .url = "https://secret.example/1",
                                    .metric = std::nullopt});
        }
        store::record_snapshot(trends, record);
    };
    const support::UtcTime morning = kStart + 1h;
    for (const char* id : {"a", "b", "c", "d", "reddit"}) crawl(morning, id, {"いつもの話"});
    const support::UtcTime next = morning + 24h;
    crawl(next, "a", {"星空ロボ続編を発表", "架空祭りと星空ロボ"});
    crawl(next, "b", {"星空ロボ続編の発表に驚き", "星空ロボと架空祭り"});
    crawl(next, "c", {"星空ロボ、@someone も反応", "架空祭り開幕"});
    crawl(next, "d", {"星空ロボとは"});
    crawl(next, "reddit", {"星空ロボを買った"});
    TENDENTIA_CHECK(run_due_days(trends, analysis, next + 1h, [] { return false; }) == 2);

    const Outlook outlook = read_outlook(analysis).value();
    const TopicOutlook& robot = outlook.topics.front();
    TENDENTIA_CHECK_TEXT(robot.topic.topic.title, "星空ロボ");
    TENDENTIA_CHECK(robot.cause && robot.cause->cause.is_start_known && !robot.cause->seen_before);
    TENDENTIA_CHECK_TEXT(labels(robot.cause->cause), "発表2 ");
    TENDENTIA_CHECK(robot.cause->related == std::vector<std::string>{"架空祭"});
    TENDENTIA_CHECK(robot.cause->cause.genres == std::vector{trend::Genre::Game});
    std::string evidence;
    for (const Mention& line : robot.cause->cause.evidence)
        evidence += line.site_name + ":" + line.text + "\n";
    TENDENTIA_CHECK(evidence.contains("媒体a:星空ロボ続編を発表"));
    TENDENTIA_CHECK(!evidence.contains("someone") && !evidence.contains("買った") &&
                    !evidence.contains("secret"));
}
