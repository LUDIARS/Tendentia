// Domain: trend-analysis
#include "research/answer_check.h"
#include "research/context_note.h"
#include "research/page_proof.h"
#include "testing.h"

#include <chrono>
#include <string>

namespace {

using namespace std::chrono_literals;
using namespace tendentia;
using namespace tendentia::research;
using grok::Job;
using portus::Json;

Json finding(const char* claim, const char* where, Json url) {
    return Json::object({{"kind", "trigger"},
                         {"claim", claim},
                         {"where", where},
                         {"url", std::move(url)},
                         {"at", "2026-12-24T10:00:00+09:00"},
                         {"note", "決めていない欄"}});
}

Json findings(Json::Array rows) { return Json::object({{"findings", Json(std::move(rows))}}); }

const std::vector<NumberedEvidence>& evidence() {
    static const std::vector<NumberedEvidence> lines{{.number = 1,
                                                      .text = "星空ロボ続編を発表",
                                                      .site_name = "架空新聞",
                                                      .time_text = "12/24 09:00"},
                                                     {.number = 2,
                                                      .text = "星空ロボ、3 月に発売へ",
                                                      .site_name = "見本通信",
                                                      .time_text = "12/24 11:00"}};
    return lines;
}

std::string notes_text(const std::string& answer) {
    const auto notes = read_notes(answer, "星空ロボ", evidence());
    if (!notes) return notes.error().message;
    std::string text;
    for (const ContextNote& note : *notes) {
        text += note.text;
        for (const int number : note.evidence) text += "[" + std::to_string(number) + "]";
    }
    return text;
}

std::string sentence(const std::string& text, const std::string& numbers) {
    return R"({"sentences":[{"text":")" + text + R"(","evidence":[)" + numbers + "]}]}";
}

} // namespace

TENDENTIA_TEST("答えの検査: 決めた欄だけを写し、名前や X の URL のある行を捨てる") {
    const auto checked = check_answer(
        Job::Context,
        findings({finding("続編が発表された", "web", "https://news.example/1"),
                  finding("@someone が広めた", "web", "https://news.example/2"),
                  finding("続編が発表された", "web", "https://x.com/a/status/1"),
                  finding("続編が発表された", "web", "file:///etc/passwd"),
                  finding("驚く声が多い", "x", Json()),
                  finding("驚く声が多い", "x", "https://news.example/3"), Json("文")}));
    TENDENTIA_CHECK(checked && checked->rows.size() == 2 && checked->dropped == 5);
    TENDENTIA_CHECK_TEXT(checked->rows[0].dump(),
                         R"({"kind":"trigger","claim":"続編が発表された","where":"web",)"
                         R"("url":"https://news.example/1","at":"2026-12-24T10:00:00+09:00"})");
    TENDENTIA_CHECK(!checked->rows[1].at("url").is_string());
}

TENDENTIA_TEST("答えの検査: 外側の形が違えば全部を捨て、行の数は上限で切る") {
    TENDENTIA_CHECK(!check_answer(Job::Context, Json::object({{"items", Json::array()}})));
    TENDENTIA_CHECK(!check_answer(Job::Daily, Json("文")));
    Json::Array many;
    for (int i = 0; i < 20; ++i) many.push_back(finding("発表", "web", "https://news.example/1"));
    const auto checked = check_answer(Job::Context, findings(std::move(many)));
    TENDENTIA_CHECK(checked->rows.size() == 12 && checked->dropped == 8);
}

TENDENTIA_TEST("答えの検査: 8 つの仕事の見本の形を、どれも 1 行ずつ受け取る") {
    const auto count = [](Job job, const char* text) {
        const auto checked = check_answer(job, Json::parse(text));
        return checked ? std::ssize(checked->rows) : -1;
    };
    TENDENTIA_CHECK(count(Job::Daily, R"({"items":[{"genre":"game","topic":"星空ロボ",
        "attention":"続編が決まった","seen_on":"web","url":"https://n.example/1",
        "published_at":"2026-12-24T10:00:00+09:00"}],"missing":[]})") == 1);
    TENDENTIA_CHECK(count(Job::AudienceDaily, R"({"items":[{"audience":"age_10s","topic":"星空ロボ",
        "why_this_audience":"学校の話と一緒に出る","basis":"x_tendency","url":null}]})") == 1);
    TENDENTIA_CHECK(count(Job::Calendar, R"({"items":[{"title":"架空祭り","kind":"event",
        "genre":"life","starts_at":"2026-12-31","keywords":["架空祭り"],
        "url":"https://n.example/2"}]})") == 1);
    TENDENTIA_CHECK(count(Job::ProfileWords, R"({"profile_words":[{"group":"age_20s",
        "words":["20代"],"confusing":["20代の娘"],"note":""}],"missing":[]})") == 1);
    TENDENTIA_CHECK(count(Job::CauseSamples, R"({"trend_causes":[{"topic":"星空ロボ",
        "category":"アニメ","started_at":"2026-12-01T10:00:00+09:00","trigger":"放送",
        "cause":"最終回が放送された","background":"10 月から放送","url":"https://n.example/3",
        "published_at":"2026-12-01"}]})") == 1);
    TENDENTIA_CHECK(count(Job::Population, R"({"sources":[{"scope":"アニメを見る人",
        "measure":"年に 1 回以上見た人の割合","value":"41.2%","unit":"%","group":"all",
        "region":"japan","sample_size":1800,"period":"2025 年","publisher":"架空調査",
        "url":"https://n.example/4"}]})") == 1);
    TENDENTIA_CHECK(count(Job::MissReview, R"({"found":false,"events":[],"missing":[]})") == 0);
    TENDENTIA_CHECK(count(Job::MissReview, R"({"found":true,"events":[{"event":"公演が延びた",
        "effect":"longer","known_before":"no","url":"https://n.example/5",
        "at":"2026-12-24"}]})") == 1);
}

TENDENTIA_TEST("ページの確かめ: タグと script を除いた文に、話題の言葉と日時と値があるかを見る") {
    const std::string page =
        R"(<html><head><meta property="article:published_time" content="2026-12-24T10:00:00+09:00">)"
        R"(<script>var hidden = "隠れた話題";</script></head><body><h1>星空 ロボ&amp;仲間</h1>)"
        R"(<p>来場者は 12,345 人。Star Boat も出る</p></body></html>)";
    const PageReader read = [&](const std::string&) { return support::Expected(page); };
    const auto prove = [&](std::vector<std::string> words, std::optional<std::string> value,
                           std::optional<TimeWindow> window) {
        return prove_page({.url = "https://news.example/1",
                           .any_words = std::move(words),
                           .value = std::move(value),
                           .window = window},
                          read);
    };
    const support::UtcTime published = support::time_from_iso("2026-12-24T01:00:00.000Z").value();
    TENDENTIA_CHECK(page_time(page) == published);
    TENDENTIA_CHECK_TEXT(prove({"星空ロボ"}, std::nullopt, std::nullopt)->site, "news.example");
    TENDENTIA_CHECK(
        prove({"無い話題", "ロボ&仲間"}, "12345", TimeWindow{published, published + 1h}));
    TENDENTIA_CHECK(!prove({"隠れた話題"}, std::nullopt, std::nullopt));
    TENDENTIA_CHECK(!prove({"oat"}, std::nullopt, std::nullopt)); // 語の途中
    TENDENTIA_CHECK(!prove({"星空ロボ"}, "2,345", std::nullopt)); // 数の途中
    TENDENTIA_CHECK(!prove({"星空ロボ"}, std::nullopt, TimeWindow{published + 1h, published + 2h}));
    const PageReader broken = [](const std::string&) -> support::Expected<std::string> {
        return support::failure("HTTP 404");
    };
    TENDENTIA_CHECK(!prove_page({.url = "https://news.example/1",
                                 .any_words = {"星空ロボ"},
                                 .value = std::nullopt,
                                 .window = std::nullopt},
                                broken));
}

TENDENTIA_TEST("理由の文: 証拠の番号のある文だけを通し、証拠に無い名前と数字のある文を捨てる") {
    TENDENTIA_CHECK_TEXT(notes_text("答えです\n```json\n" +
                                    sentence("続編の発表がきっかけの可能性がある", "1") + "\n```"),
                         "続編の発表がきっかけの可能性がある[1]");
    TENDENTIA_CHECK_TEXT(notes_text(sentence("3 月に発売される", "2")), "3 月に発売される[2]");
    TENDENTIA_CHECK_TEXT(notes_text(sentence("3 月に発売される", "1")), ""); // 挙げた証拠に無い数字
    TENDENTIA_CHECK_TEXT(notes_text(sentence("続編が発表された", "")), "");
    TENDENTIA_CHECK_TEXT(notes_text(sentence("続編が発表された", "9")), "");
    TENDENTIA_CHECK_TEXT(notes_text(sentence("架空監督が発表した", "1")), "");
    TENDENTIA_CHECK_TEXT(notes_text(sentence("@someone が発表した", "1")), "");
    TENDENTIA_CHECK_TEXT(notes_text("分かりません"), "文章の答えの形が違います");
}
