// Domain: trend-analysis
#include "morning/report_writer.h"

#include "analysis/private_text.h"
#include "analysis/trend_day.h"
#include "morning/evidence_sites.h"
#include "morning/report_text.h"
#include "trend/trend_key.h"

#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <format>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

constexpr std::chrono::hours kJapanOffset{9};

// "2026-12-16 07:00" (日本時間)
std::string japan_minute(support::UtcTime time) {
    constexpr std::size_t kDateBytes = 10;
    constexpr std::size_t kClockAt = 11;
    constexpr std::size_t kClockBytes = 5;
    const std::string text = support::iso_text(time + kJapanOffset);
    return text.substr(0, kDateBytes) + " " + text.substr(kClockAt, kClockBytes);
}

std::int64_t site_count_of(const trend::Overview& overview, std::string_view key) {
    const auto hit = std::ranges::find(overview.cross_hits, key, &trend::CrossHit::key);
    return hit == overview.cross_hits.end() ? 1 : std::ssize(hit->sources);
}

// 報告の 1 行に、そのまま書ける URL か
bool is_plain_url(std::string_view url) {
    const bool is_web = url.starts_with("https://") || url.starts_with("http://");
    return is_web && url.find_first_of(" \t\r\n()") == std::string_view::npos;
}

// 載せられない行なら nullopt
std::optional<PickedTopic> topic_from(const trend::Overview& overview, trend::Genre genre,
                                      const trend::ItemRow& row, const analysis::SourceFacts& facts,
                                      support::UtcTime since) {
    // 初めての巡回では、いつ出た話題か分からない
    if (row.movement.status == trend::MovementStatus::Unknown || !row.first_seen_at)
        return std::nullopt;
    const auto first_seen = support::time_from_iso(*row.first_seen_at);
    if (!first_seen || *first_seen < since) return std::nullopt;
    const std::string url = row.item.url.value_or("");
    if (!is_plain_url(url) || has_personal(url) || analysis::has_personal_mark(row.item.title))
        return std::nullopt;
    const analysis::PlacedHeadline headline = analysis::place_headline(row.item.title, facts);
    PickedTopic topic{.genre = genre,
                      .topic = portus::web::js::collapse_whitespace(headline.text),
                      .site_count = site_count_of(overview, trend::trend_key(row.item.title)),
                      .source_name = headline.site_name,
                      .rank = row.item.rank,
                      .url = url,
                      .first_seen_at = *first_seen};
    if (topic.topic.empty()) return std::nullopt;
    return topic;
}

std::vector<PickedTopic> candidates_in(const trend::Overview& overview,
                                       const trend::GenreRanking& ranking,
                                       const analysis::SourceBook& sources,
                                       support::UtcTime since) {
    std::vector<PickedTopic> topics;
    for (const trend::SourceRanking& source : ranking.sources) {
        const analysis::SourceFacts facts = sources.facts(source.source.id);
        if (facts.is_user_posts) continue;
        for (const trend::ItemRow& row : source.items) {
            auto topic = topic_from(overview, ranking.genre, row, facts, since);
            if (topic) topics.push_back(*std::move(topic));
        }
    }
    std::ranges::stable_sort(topics, {}, [](const PickedTopic& topic) {
        return std::pair(-topic.site_count, topic.rank);
    });
    return topics;
}

// 日付は「12/15 21:10」の形で書く。「12月15日」と書くと、集計が予定と読んでしまう
std::string attention_of(const PickedTopic& topic) {
    std::string text = support::japan_time_text(topic.first_seen_at) + " に初めて一覧に出た。";
    if (topic.site_count > 1) text += std::format("{} サイトに出ている。", topic.site_count);
    return text + std::format("{} の {} 位。",
                              portus::web::js::collapse_whitespace(topic.source_name), topic.rank);
}

// 今までの報告と同じ分野の名前。画面の名前とは、総合だけが違う
std::string_view report_genre(trend::Genre genre) {
    return genre == trend::Genre::General ? "総合" : trend::genre_label(genre);
}

std::string section_of(std::size_t number, trend::Genre genre, const PickedTopic* topic) {
    const std::string heading = std::format("\n## {}. {}\n\n", number, report_genre(genre));
    if (topic == nullptr) return heading + "- 未取得: この時間に新しく出た話題が見つからない\n";
    return heading + std::format("- 話題: {}\n- 何が注目されたか: {}\n- 根拠: {} {} ／ {}\n",
                                 topic->topic, attention_of(*topic),
                                 portus::web::js::collapse_whitespace(topic->source_name),
                                 topic->url, japan_minute(topic->first_seen_at));
}

} // namespace

std::vector<PickedTopic> pick_topics(const trend::Overview& overview,
                                     const analysis::SourceBook& sources, support::UtcTime since) {
    std::vector<PickedTopic> picked;
    std::set<std::string, std::less<>> used;
    for (const trend::GenreRanking& ranking : overview.genres) {
        for (PickedTopic& topic : candidates_in(overview, ranking, sources, since)) {
            if (!used.insert(trend::trend_key(topic.topic)).second) continue;
            picked.push_back(std::move(topic));
            break;
        }
    }
    return picked;
}

support::Expected<WrittenReport> write_report(const trend::Overview& overview,
                                              const analysis::SourceBook& sources,
                                              support::UtcTime now) {
    const auto crawled = support::time_from_iso(overview.last_crawled_at.value_or(""));
    if (!crawled || now - *crawled > std::chrono::days(1))
        return support::failure("この 1 日の巡回の記録が無いので、朝の報告を書けません");
    const auto today = std::chrono::floor<std::chrono::days>(*crawled + kJapanOffset);
    const support::UtcTime since = analysis::start_of(today - std::chrono::days(1));
    const std::vector<PickedTopic> topics = pick_topics(overview, sources, since);

    std::string sections;
    std::vector<std::string> missing;
    std::size_t number = 0;
    for (const trend::Genre genre : trend::all_genres()) {
        const auto topic = std::ranges::find(topics, genre, &PickedTopic::genre);
        const bool is_missing = topic == topics.end();
        if (is_missing) missing.emplace_back(report_genre(genre));
        sections += section_of(++number, genre, is_missing ? nullptr : &*topic);
    }
    const std::string date = analysis::day_text(today);
    return WrittenReport{
        .date = date,
        .text =
            std::format("# Tendentia — {}分野の話題 {}\n\n- 日付: {}\n"
                        "- 調べた時間の範囲: {} 〜 {} (JST)\n- 話題の件数: {}件\n"
                        "- 未取得の分野: {}\n調査方法: 公開ページの巡回 (tendentia-server)\n",
                        trend::kGenreCount, date, date, japan_minute(since), japan_minute(*crawled),
                        topics.size(), missing.empty() ? "なし" : joined(missing, "、")) +
            sections};
}

} // namespace tendentia::morning
