// Domain: trend-analysis
#include "analysis/cause_store.h"

#include <portus/json.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <set>
#include <utility>

namespace tendentia::analysis {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;

constexpr std::size_t kMaxTopics = 60;

Json triggers_json(std::span<const TriggerHint> hints) {
    Json written = Json::array();
    for (const TriggerHint& hint : hints)
        written.push_back(Json::object(
            {{"id", std::string(trigger_id(hint.trigger))}, {"sites", hint.site_count}}));
    return written;
}

std::vector<TriggerHint> triggers_from(const std::string& text) {
    std::vector<TriggerHint> hints;
    const Json written = Json::parse(text);
    for (const Json& hint : written.items()) {
        const auto trigger = trigger_from_id(hint.at("id").as_string());
        if (trigger)
            hints.push_back(
                {.trigger = *trigger,
                 .site_count = static_cast<std::int64_t>(hint.at("sites").as_number())});
    }
    return hints;
}

Json genres_json(std::span<const trend::Genre> genres) {
    Json written = Json::array();
    for (const trend::Genre genre : genres) written.push_back(std::string(trend::genre_id(genre)));
    return written;
}

std::vector<trend::Genre> genres_from(const std::string& text) {
    std::vector<trend::Genre> genres;
    const Json written = Json::parse(text);
    for (const Json& id : written.items())
        if (const auto genre = trend::genre_from_id(id.as_string())) genres.push_back(*genre);
    return genres;
}

struct TopicLines {
    const RecordedTopic* topic = nullptr;
    std::vector<std::size_t> lines; // mentions の番号
};

std::vector<TopicLines> lines_of(std::span<const RecordedTopic> topics,
                                 std::span<const Mention> mentions) {
    std::vector<HeadlineText> texts;
    texts.reserve(mentions.size());
    for (const Mention& mention : mentions) texts.emplace_back(mention.text);
    std::vector<TopicLines> found;
    for (const RecordedTopic& topic : topics) {
        TopicLines& lines = found.emplace_back(TopicLines{.topic = &topic, .lines = {}});
        const TopicName name(topic.topic.key);
        for (std::size_t at = 0; at < texts.size(); ++at)
            if (texts[at].has(name)) lines.lines.push_back(at);
    }
    return found;
}

bool share_a_name(const std::string& a, const std::string& b) {
    return a.contains(b) || b.contains(a);
}

// 2 つ以上の見出しに一緒に出ている話題を、多い順に 3 つまで
std::vector<std::string> related_to(const TopicLines& topic, std::span<const TopicLines> all) {
    constexpr std::size_t kMaxRelated = 3;
    constexpr std::size_t kMinShared = 2;
    std::vector<std::pair<std::size_t, std::string>> shared;
    for (const TopicLines& other : all) {
        if (share_a_name(topic.topic->topic.key, other.topic->topic.key)) continue; // 自分も除く
        std::vector<std::size_t> both;
        std::ranges::set_intersection(topic.lines, other.lines, std::back_inserter(both));
        if (both.size() >= kMinShared) shared.emplace_back(both.size(), other.topic->topic.title);
    }
    std::ranges::stable_sort(shared, std::greater(), [](const auto& entry) { return entry.first; });
    std::vector<std::string> titles;
    for (auto& [count, title] : shared) {
        if (titles.size() == kMaxRelated) break;
        titles.push_back(std::move(title));
    }
    return titles;
}

std::optional<TrendDay> last_seen_before(Database& analysis, const RecordedTopic& topic) {
    std::optional<TrendDay> day;
    analysis.prepare("SELECT MAX(day) FROM analysis_topics WHERE topic_key = ? AND day < ?")
        .bind_all(topic.topic.key, day_text(topic.first_day))
        .for_each([&](const Statement& row) {
            if (const auto text = row.column_optional<std::string>(0)) day = day_from_text(*text);
        });
    return day;
}

} // namespace

void record_causes(Database& analysis, TrendDay day, std::span<const TopicCause> causes) {
    Statement insert_cause = analysis.prepare(
        "INSERT INTO analysis_causes (day, topic_key, started_at, is_start_known, triggers, "
        "genres, related, seen_before) VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    Statement insert_evidence = analysis.prepare(
        "INSERT INTO analysis_evidence (day, topic_key, number, origin, site_name, at, text) "
        "VALUES (?, ?, ?, 'headline', ?, ?, ?)");
    for (const TopicCause& found : causes) {
        Json related = Json::array();
        for (const std::string& title : found.related) related.push_back(title);
        insert_cause
            .bind_all(
                day_text(day), found.topic_key, support::iso_text(found.cause.started_at),
                found.cause.is_start_known ? 1 : 0, triggers_json(found.cause.triggers).dump(),
                genres_json(found.cause.genres).dump(), related.dump(),
                found.seen_before ? std::optional(day_text(*found.seen_before)) : std::nullopt)
            .run();
        int number = 0;
        for (const Mention& evidence : found.cause.evidence) {
            insert_evidence
                .bind_all(day_text(day), found.topic_key, ++number, evidence.site_name,
                          support::iso_text(evidence.at), evidence.text)
                .run();
        }
    }
}

std::map<std::string, TopicCause> causes_on(Database& analysis, TrendDay day) {
    std::map<std::string, TopicCause> causes;
    analysis
        .prepare(
            "SELECT topic_key, started_at, is_start_known, triggers, genres, related, seen_before "
            "FROM analysis_causes WHERE day = ?")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            TopicCause found{.topic_key = row.column_text(0),
                             .cause = {.started_at = support::time_from_iso(row.column_text(1))
                                                         .value_or(support::UtcTime{}),
                                       .is_start_known = row.column_int64(2) != 0,
                                       .evidence = {},
                                       .triggers = triggers_from(row.column_text(3)),
                                       .genres = genres_from(row.column_text(4))},
                             .seen_before = std::nullopt,
                             .related = {}};
            const Json related = Json::parse(row.column_text(5));
            for (const Json& title : related.items()) found.related.push_back(title.as_string());
            if (const auto before = row.column_optional<std::string>(6))
                found.seen_before = day_from_text(*before);
            causes.emplace(found.topic_key, std::move(found));
        });
    analysis
        .prepare(
            "SELECT topic_key, site_name, at, text, origin FROM analysis_evidence WHERE day = ? "
            "ORDER BY topic_key, number")
        .bind_all(day_text(day))
        .for_each([&](const Statement& row) {
            const auto cause = causes.find(row.column_text(0));
            if (cause == causes.end()) return;
            cause->second.cause.evidence.push_back(
                {.text = row.column_text(3),
                 .site = row.column_text(1),
                 .site_name = row.column_text(1),
                 .genre = trend::Genre::General,
                 .at = support::time_from_iso(row.column_text(2)).value_or(support::UtcTime{}),
                 .is_from_grok = row.column_text(4) == "grok"});
        });
    return causes;
}

std::vector<TopicCause> find_causes(Database& analysis, std::span<const RecordedTopic> topics,
                                    std::span<const Mention> mentions,
                                    support::UtcTime window_start) {
    std::vector<RecordedTopic> widest(topics.begin(), topics.end());
    std::ranges::stable_sort(widest, is_wider);
    if (widest.size() > kMaxTopics) widest.resize(kMaxTopics);
    const std::vector<TopicLines> all = lines_of(widest, mentions);
    std::vector<TopicCause> causes;
    for (const TopicLines& topic : all) {
        std::vector<Mention> own;
        for (const std::size_t at : topic.lines) own.push_back(mentions[at]);
        std::optional<Cause> cause = find_cause(own, window_start);
        if (!cause) continue;
        causes.push_back({.topic_key = topic.topic->topic.key,
                          .cause = *std::move(cause),
                          .seen_before = last_seen_before(analysis, *topic.topic),
                          .related = related_to(topic, all)});
    }
    return causes;
}

} // namespace tendentia::analysis
