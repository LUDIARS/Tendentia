// Domain: trend-analysis
#include "morning/doc_sections.h"

#include "morning/report_text.h"

#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <iterator>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace tendentia::morning {
namespace {

using Cells = std::vector<std::string>;

constexpr std::string_view kParagraph = "\n\n";

// "12月16日"。月だけの日付は "2027年3月"
std::string short_date(std::string_view date) {
    const DateParts parts = date_parts(date);
    return parts.day == 0 ? std::format("{}年{}月", parts.year, parts.month)
                          : std::format("{}月{}日", parts.month, parts.day);
}

// 今年でなければ、年を付ける
std::string dated(std::string_view date, std::string_view latest_date) {
    const DateParts parts = date_parts(date);
    if (parts.day == 0 || parts.year == date_parts(latest_date).year) return short_date(date);
    return std::format("{}年{}", parts.year, short_date(date));
}

std::string short_topic(std::string_view topic) {
    constexpr std::size_t kLongestTopic = 44;
    return clipped(topic, kLongestTopic);
}

// 小数 1 桁。ちょうど真ん中の値は、JavaScript の toFixed と同じく切り上げる
std::string percent(double share) {
    constexpr double kPercent = 100;
    constexpr double kTwentieths = 20;
    const double value = share * kPercent;
    const double halves = value * kTwentieths;
    const bool is_middle = std::fma(value, kTwentieths, -halves) == 0 &&
                           std::floor(halves) == halves && std::fmod(halves, 2) != 0;
    return std::format("{:.1f}%", is_middle ? (halves + 1) / kTwentieths : value);
}

std::string table_cell(std::string_view text) {
    std::string cell;
    for (const char letter : portus::web::js::collapse_whitespace(text)) {
        if (letter == '|') {
            cell += "／";
        } else {
            cell += letter;
        }
    }
    return cell;
}

std::string table_row(const Cells& cells) { return "| " + joined(cells, " | ") + " |"; }

std::string table(const Cells& header, const std::vector<Cells>& rows) {
    Cells lines{table_row(header), table_row(Cells(header.size(), "---"))};
    for (const Cells& row : rows) {
        Cells cells;
        std::ranges::transform(row, std::back_inserter(cells), table_cell);
        lines.push_back(table_row(cells));
    }
    return joined(lines, "\n");
}

template <class Range, class ToText>
std::string listed(const Range& items, std::string_view separator, ToText to_text) {
    std::vector<std::string> texts;
    for (const auto& item : items) texts.push_back(to_text(item));
    return joined(texts, separator);
}

std::string quoted_words(std::span<const std::string> words) {
    return listed(words, "", [](const std::string& word) { return "「" + word + "」"; });
}

std::string overview(const ReportSummary& summary) {
    std::int64_t topics = 0;
    std::int64_t continued = 0;
    SourceCount sources;
    std::vector<std::string> missing_days;
    std::vector<std::string> x_days;
    std::size_t missing = 0;
    for (const DayTotals& day : summary.days) {
        topics += day.topics;
        continued += day.continued;
        sources.x += day.sources.x;
        sources.web += day.sources.web;
        missing += day.missing_genres.size();
        if (!day.missing_genres.empty())
            missing_days.push_back(short_date(day.date) + " " + joined(day.missing_genres, "・"));
        if (day.sources.x > 0) x_days.push_back(short_date(day.date));
    }
    const std::int64_t evidence = sources.x + sources.web;
    Cells lines;
    lines.push_back(std::format(
        "{}〜{}の報告 {} 本から {} 件の話題を読み取りました。同じ分野で前日から続いた話題は {} "
        "件で、朝の話題は日ごとにほぼ入れ替わります。",
        short_date(summary.report_dates.front()), short_date(summary.latest_date()),
        summary.report_dates.size(), topics, continued));
    lines.push_back(std::format("未取得は {} 件です{}。", missing,
                                missing > 0 ? " (" + joined(missing_days, "、") + ")" : ""));
    lines.push_back(summary.missing_dates.empty()
                        ? "期間内に報告の欠けた日はありません。"
                        : "報告の欠けた日: " + listed(summary.missing_dates, "、", short_date) +
                              "。");
    lines.push_back(
        sources.x == 0
            ? std::format("根拠 {} 件はすべてニュース記事などのウェブページです。", evidence)
            : std::format("根拠 {} 件のうち X の投稿は {} 件で、{}の報告にあります。", evidence,
                          sources.x, joined(x_days, "、")));
    return "## 概況" + std::string(kParagraph) + joined(lines, kParagraph);
}

std::string grid_reading(const ReportSummary& summary) {
    constexpr std::size_t kNamed = 3;
    std::vector<GenreRow> rows;
    std::ranges::copy_if(summary.genres, std::back_inserter(rows),
                         [](const GenreRow& row) { return row.history.continued_days > 0; });
    if (rows.empty()) return "前日から話題が続いた分野はありません。";
    std::ranges::stable_sort(rows, {}, [](const GenreRow& row) {
        return std::pair(-row.history.continued_days, row.number.value_or(0));
    });
    const std::string top = listed(rows | std::views::take(kNamed), "、", [](const GenreRow& row) {
        return std::format("{} ({} 回)", row.history.genre, row.history.continued_days);
    });
    return std::format("前日からの続きが多い分野は {} です。{} 分野は一度も続きがありません。", top,
                       summary.genres.size() - rows.size());
}

std::string thread_name(const TopicThread& thread) {
    return quoted_words(
        std::span(thread.label).first(std::min<std::size_t>(2, thread.label.size())));
}

std::string long_threads(const ReportSummary& summary, std::vector<const TopicThread*> threads) {
    std::ranges::stable_sort(threads, std::greater{}, [](const TopicThread* thread) {
        return std::pair(std::string_view(thread->days.back()), thread->days.size());
    });
    std::vector<Cells> rows;
    for (const TopicThread* thread : threads) {
        rows.push_back({dated(thread->days.front(), summary.latest_date()) + "〜" +
                            short_date(thread->days.back()),
                        std::format("{} 日", thread->days.size()), joined(thread->genres, "、"),
                        thread_name(*thread) + " " +
                            short_topic(thread->entries.front()->topic.value_or(""))});
    }
    return "### 2 日以上続いた話題" + std::string(kParagraph) +
           table({"期間", "出た日数", "分野", "重なった語と最初の話題"}, rows);
}

std::string wide_threads(const ReportSummary& summary, std::vector<const TopicThread*> threads) {
    std::ranges::stable_sort(threads, std::greater{}, [](const TopicThread* thread) {
        return std::string_view(thread->days.front());
    });
    std::vector<Cells> rows;
    for (const TopicThread* thread : threads) {
        rows.push_back({dated(thread->days.front(), summary.latest_date()),
                        joined(thread->genres, "、"), thread_name(*thread)});
    }
    return "### 同じ日に複数の分野へ出た話題" + std::string(kParagraph) +
           table({"日付", "分野", "重なった語"}, rows);
}

// どの分野にも出る語と分野の名前は、挙げても何も分からないので外す
std::vector<Cells> fixture_rows(const ReportSummary& summary) {
    constexpr std::size_t kMaxRows = 12;
    std::vector<Cells> rows;
    for (const FixtureWord& word : summary.fixtures) {
        if (!word.is_generic && rows.size() < kMaxRows)
            rows.push_back({word.genre, word.term, std::format("{} 日", word.days)});
    }
    return rows;
}

std::string threads_section(const ReportSummary& summary) {
    std::vector<const TopicThread*> long_ones;
    std::vector<const TopicThread*> wide_ones;
    for (const TopicThread& thread : summary.threads) {
        if (thread.days.size() >= 2) {
            long_ones.push_back(&thread);
        } else if (thread.genres.size() >= 2) {
            wide_ones.push_back(&thread);
        }
    }
    Cells parts{
        std::format("## 続いた話題と分野をまたいだ話題\n\n2 日以上にわたって出た話題は {} "
                    "件、同じ日に複数の分野へ出た話題は {} 件です。語の重なりで機械的に判定"
                    "しています。",
                    long_ones.size(), wide_ones.size())};
    if (!long_ones.empty()) parts.push_back(long_threads(summary, long_ones));
    if (!wide_ones.empty()) parts.push_back(wide_threads(summary, wide_ones));
    const std::vector<Cells> fixtures = fixture_rows(summary);
    if (!fixtures.empty())
        parts.push_back(
            "### 分野の常連語\n\n1 つの分野で 4 日に 1 日以上出る語です。日次のまとめ"
            "記事や連載、同じブランドの繰り返しが入ります。\n\n" +
            table({"分野", "語", "出た日数"}, fixtures));
    return joined(parts, kParagraph);
}

// 同じ日付・同じ分野の予定は、最初に報告された 1 件にまとめる
std::vector<ScheduledEvent> merged_events(std::vector<ScheduledEvent> events) {
    std::ranges::stable_sort(events, {}, &ScheduledEvent::reported_on);
    std::vector<ScheduledEvent> merged;
    for (ScheduledEvent& event : events) {
        const bool is_known = std::ranges::any_of(merged, [&event](const ScheduledEvent& known) {
            return known.date == event.date && known.genre == event.genre;
        });
        if (!is_known) merged.push_back(std::move(event));
    }
    std::ranges::stable_sort(merged, {}, [](const ScheduledEvent& event) {
        return std::pair(std::string_view(event.date), std::string_view(event.genre));
    });
    return merged;
}

std::string past_check_text(const ReportSummary& summary) {
    if (summary.past_events.empty())
        return "日付の過ぎた予定はまだ無く、予定日に話題が戻るかは確かめられていません。";
    return std::format(
        "日付の過ぎた予定 {} 件のうち、その日か翌日の報告に同じ話題が戻ったのは {} 件です。",
        summary.past_events.size(),
        std::ranges::count(summary.past_events, true, &CheckedEvent::has_reappeared));
}

std::string schedule_section(const ReportSummary& summary) {
    constexpr std::size_t kMaxRows = 30;
    const std::vector<ScheduledEvent> events = merged_events(summary.upcoming);
    std::vector<Cells> rows;
    for (const ScheduledEvent& event : events | std::views::take(kMaxRows)) {
        rows.push_back({dated(event.date, summary.latest_date()), event.genre, event.text,
                        short_date(event.reported_on)});
    }
    std::string text = std::format(
        "## 予定表\n\n報告の本文に書かれた{}以降の予定は {} 件です{}。発売・放送開始・施行などの"
        "日付で、月だけ分かるものは月で載せています。\n\n",
        short_date(summary.latest_date()), events.size(),
        events.size() > rows.size() ? std::format(" (近い順に {} 件を載せています)", rows.size())
                                    : "");
    if (!rows.empty())
        text += table({"予定日", "分野", "本文の記述", "報告日"}, rows) + std::string(kParagraph);
    return text + past_check_text(summary);
}

std::string rates_text(const ReportSummary& summary) {
    const bool has_first = !summary.rates.empty() && summary.rates.front().bucket == "1日目";
    if (!has_first) return "翌日の報告と比べられる日がまだ無く、見込みは出せません。";
    const ContinuationRate& first = summary.rates.front();
    return std::format(
        "初めて出た話題が翌日も同じ分野に残ったのは {} 回中 {} 回 ({}) です。{}の報告も、ほとんどの"
        "分野が新しい話題になる見込みです。",
        first.observed, first.continued, percent(first.rate()),
        short_date(date_after(summary.latest_date(), 1)));
}

std::string running_text(const ReportSummary& summary) {
    const std::string latest = short_date(summary.latest_date());
    std::vector<TopicProspect> running;
    std::ranges::copy_if(summary.tomorrow, std::back_inserter(running),
                         [](const TopicProspect& topic) { return topic.streak > 1; });
    if (running.empty()) return latest + "の時点で、前日から続いている話題はありません。";
    return latest + "の時点で続いている話題: " +
           listed(running, "、",
                  [](const TopicProspect& topic) {
                      return std::format("{}「{}」({} 日目)", topic.genre, short_topic(topic.topic),
                                         topic.streak);
                  }) +
           "。";
}

std::string outlook_section(const ReportSummary& summary) {
    Cells lines{rates_text(summary)};
    std::vector<ContinuationRate> later = summary.rates;
    std::erase_if(later, [](const ContinuationRate& rate) { return rate.bucket == "1日目"; });
    if (!later.empty())
        lines.push_back("続いている話題がさらに翌日も残った回数: " +
                        listed(later, "、",
                               [](const ContinuationRate& rate) {
                                   return std::format("{}は {} 回中 {} 回", rate.bucket,
                                                      rate.observed, rate.continued);
                               }) +
                        "。");
    lines.push_back(running_text(summary));
    std::vector<std::string> active;
    for (const TopicThread& thread : summary.threads) {
        if (thread.days.back() == summary.latest_date() && thread.genres.size() >= 2)
            active.push_back(quoted_words(thread.label) + " (" + joined(thread.genres, "、") + ")");
    }
    if (!active.empty())
        lines.push_back(short_date(summary.latest_date()) +
                        "に複数の分野へ出ている語: " + joined(active, "、") + "。");
    std::vector<Cells> weekly;
    for (const WeeklyWord& word : summary.weekly)
        weekly.push_back({word.genre, word.term, word.weekday,
                          listed(word.seen_on, "、", short_date), short_date(word.next_date)});
    if (!weekly.empty())
        lines.push_back("毎週同じ曜日にだけ出た語と、次に出る見込みの日:\n\n" +
                        table({"分野", "語", "曜日", "出た日", "次の見込み"}, weekly));
    return "## 翌日の見込み" + std::string(kParagraph) + joined(lines, kParagraph);
}

std::string sources_section(const ReportSummary& summary) {
    std::int64_t evidence = 0;
    for (const DayTotals& day : summary.days) evidence += day.sources.web;
    std::vector<Cells> rows;
    for (const Publication& publication : summary.publications)
        rows.push_back({publication.host, std::format("{} 件", publication.count),
                        std::format("{} 分野", publication.genres.size())});
    const std::string lead =
        summary.publications.empty()
            ? "X 以外の根拠はありません。"
            : std::format("X 以外の根拠 {} 件で最も多い媒体は {} の {} 件です。", evidence,
                          summary.publications.front().host, summary.publications.front().count);
    return "## 出典の内訳" + std::string(kParagraph) + lead + std::string(kParagraph) +
           table({"媒体", "根拠に使われた数", "使われた分野"}, rows);
}

std::string method_note(const ReportSummary& summary) {
    std::vector<std::string> x_days;
    for (const DayTotals& day : summary.days)
        if (day.has_used_x) x_days.push_back(short_date(day.date));
    if (x_days.empty() || x_days.size() == summary.days.size()) return "期間中、集め方は同じです。";
    return "集め方が途中で変わっています。X 検索を使った報告は " + joined(x_days, "、") +
           "で、それ以外はウェブ検索だけです。";
}

std::string notes_section(const ReportSummary& summary) {
    const Cells notes{
        "1 分野につき 1 日 1 話題の報告なので、ここでの「続き」は報告に選ばれた話題が続いたかどうか"
        "で、世の中の話題の大きさではありません。",
        "同じ話題かどうかは、かぎ括弧の名前が 1 つ重なるか、片仮名・英字・漢字の語が 2 "
        "つ以上重なるかで決めています。別の話題を続きと数えることも、言い換えられた同じ話題を見落と"
        "す"
        "こともあります。",
        method_note(summary),
        "見込みは過去の回数をそのまま割った値です。件数が少ないうちは大きく動きます。",
        "個人の投稿の URL・アカウント名・反応の数は載せていません。",
        "集計に入っている最新の報告は" + short_date(summary.latest_date()) + "分です。",
    };
    return "## データの注意\n\n- " + joined(notes, "\n- ");
}

} // namespace

portus::Json doc_sections(const ReportSummary& summary) {
    using portus::Json;
    const GridWidget widget = grid_widget(summary);
    return Json::object(
        {{"asOf", summary.latest_date()},
         {"overview", overview(summary)},
         {"grid", Json::object({{"heading", "## 分野別の推移"},
                                {"reading", grid_reading(summary)},
                                {"widget", Json::object({{"code", widget.code},
                                                         {"caption", widget.caption}})}})},
         {"threads", threads_section(summary)},
         {"schedule", schedule_section(summary)},
         {"outlook", outlook_section(summary)},
         {"sources", sources_section(summary)},
         {"notes", notes_section(summary)}});
}

} // namespace tendentia::morning
