// Domain: trend-analysis
#include "morning/audience_transition.h"

#include "morning/daily_report.h"
#include "support/utc_time.h"

#include <portus/web/text/lower_case.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

using portus::Json;
using support::Expected;
using support::failure;

bool is_audience(std::string_view name) {
    constexpr std::array<std::string_view, 4> kAudiences{"youth", "game", "housewife", "senior"};
    return std::ranges::contains(kAudiences, name);
}

const AudienceTopic* same_topic(const std::vector<AudienceTopic>& topics,
                                const AudienceTopic& wanted) {
    for (const AudienceTopic& topic : topics)
        if (topic.audience == wanted.audience && topic.summary == wanted.summary) return &topic;
    return nullptr;
}

// 始まりと終わりのある期間で、終わりがその日のもの
bool is_window_of(const Json& written, std::string_view date) {
    const auto start = support::time_from_iso(written.at("windowStart").as_string());
    const auto end = support::time_from_iso(written.at("windowEnd").as_string());
    return start && end && *start < *end && written.at("windowEnd").as_string().starts_with(date);
}

std::string notes_for(const ReviewedTopics& reviewed, std::string_view date,
                      const AudienceTopic& topic) {
    std::string text;
    for (const TopicNote& note : reviewed.notes) {
        if (note.date == date && (note.audience.empty() || note.audience == topic.audience) &&
            topic.topic.starts_with(note.topic_prefix))
            text += note.text;
    }
    return text;
}

// 片方の日だけに出た話題。is_today なら今日のほう
AudienceMove one_sided(const AudienceComparison& comparison, const ReviewedTopics& reviewed,
                       const AudienceTopic& topic, bool is_today) {
    AudienceMove move{
        .audience = topic.audience, .summary = topic.summary, .movement = {}, .note = {}};
    if (comparison.morning_topics.contains(topic.topic)) {
        move.movement = "different-series";
        move.note = "朝の別系列に同じ話題の見出しがある。同系列の両日掲載は確認できない。";
    } else if (!comparison.yesterday) {
        move.movement = "unknown";
        move.note = "前日の同系列集計がなく、別系列にも同じ見出しを確認できない。";
    } else {
        move.movement = is_today ? "new" : "dropped";
        move.note = (is_today ? comparison.date : date_after(comparison.date, -1)) +
                    "のこの層の一覧だけに掲載。" + notes_for(reviewed, comparison.date, topic);
    }
    return move;
}

} // namespace

Expected<ReviewedTopics> read_reviewed_topics(const Json& written) {
    ReviewedTopics reviewed;
    for (const Json& pair : written.at("topics").items()) {
        const Json::Array& texts = pair.items();
        if (texts.size() != 2 || texts[0].as_string().empty() || texts[1].as_string().empty())
            return failure("topics の 1 行は [見出し, 文] です");
        if (!reviewed.summary_of.emplace(texts[0].as_string(), texts[1].as_string()).second)
            return failure("topics に同じ見出しが 2 つあります");
    }
    if (reviewed.summary_of.empty()) return failure("topics がありません");
    for (const Json& row : written.at("notes").items()) {
        TopicNote note{.date = row.at("date").as_string(),
                       .audience = row.at("audience").as_string(),
                       .topic_prefix = row.at("topicPrefix").as_string(),
                       .text = row.at("text").as_string()};
        const bool has_audience = note.audience.empty() || is_audience(note.audience);
        if (!is_date(note.date) || !has_audience || note.text.empty())
            return failure("notes の 1 行には date と text が要ります");
        reviewed.notes.push_back(std::move(note));
    }
    return reviewed;
}

Expected<std::vector<AudienceTopic>> read_audience_topics(const Json& written,
                                                          std::string_view date,
                                                          const ReviewedTopics& reviewed) {
    if (!is_window_of(written, date))
        return failure(std::string(date) + " の一覧の windowStart と windowEnd が不正です");
    std::vector<AudienceTopic> topics;
    for (const Json& row : written.at("items").items()) {
        const std::string& topic = row.at("topic").as_string();
        const auto summary = reviewed.summary_of.find(topic);
        if (summary == reviewed.summary_of.end())
            return failure(std::format("{} の一覧の {} 件目は、照合していない見出しです", date,
                                       topics.size() + 1));
        AudienceTopic read{
            .audience = row.at("audience").as_string(), .topic = topic, .summary = summary->second};
        if (!is_audience(read.audience) || same_topic(topics, read) != nullptr)
            return failure(std::format("{} の一覧の {} 件目は、層が不正か、同じ話題の 2 つ目です",
                                       date, topics.size() + 1));
        topics.push_back(std::move(read));
    }
    if (topics.empty()) return failure(std::string(date) + " の一覧に話題がありません");
    return topics;
}

std::vector<AudienceMove> compare_audiences(const AudienceComparison& comparison,
                                            const ReviewedTopics& reviewed) {
    const std::vector<AudienceTopic> none;
    const std::vector<AudienceTopic>& yesterday =
        comparison.yesterday ? *comparison.yesterday : none;
    std::vector<AudienceMove> moves;
    for (const AudienceTopic& first : yesterday) {
        const AudienceTopic* const last = same_topic(comparison.today, first);
        if (last == nullptr) {
            moves.push_back(one_sided(comparison, reviewed, first, false));
            continue;
        }
        moves.push_back({.audience = first.audience,
                         .summary = first.summary,
                         .movement = "continued",
                         .note = std::format("{}の「{}」と{}の「{}」は同じ話題。",
                                             date_after(comparison.date, -1), first.topic,
                                             comparison.date, last->topic)});
    }
    for (const AudienceTopic& topic : comparison.today)
        if (same_topic(yesterday, topic) == nullptr)
            moves.push_back(one_sided(comparison, reviewed, topic, true));
    return moves;
}

bool has_unsafe_text(std::string_view text) {
    constexpr auto kUnsafe = std::to_array<std::string_view>(
        {"@", "＠", "http:", "https:", "twitter.com", "x.com", "いいね", "\r", "\n"});
    constexpr std::size_t kLongNumber = 10;
    const std::string lower = portus::web::js::to_lower_case(std::string(text));
    std::size_t digits = 0;
    for (const char letter : lower) {
        digits = letter >= '0' && letter <= '9' ? digits + 1 : 0;
        if (digits == kLongNumber) return true;
    }
    return std::ranges::any_of(kUnsafe,
                               [&lower](std::string_view part) { return lower.contains(part); });
}

} // namespace tendentia::morning
