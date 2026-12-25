// Domain: trend-analysis
#include "analysis/topics.h"

#include "trend/trend_key.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>
#include <utility>

namespace tendentia::analysis {
namespace {

struct UnitView {
    std::string_view text;
    double scale;
};
constexpr std::array kUnits{UnitView{"万", 1e4}, UnitView{"億", 1e8}, UnitView{"K", 1e3},
                            UnitView{"M", 1e6}};

using NameTitles = std::map<std::string, std::string, std::less<>>; // キー → 画面に出す形

struct Candidate {
    std::string title;
    std::set<std::string_view> sites;
};

// 長い言葉 ("大谷翔平") とほとんど同じ所に出る短い言葉 ("大谷") は、長いほうにまとめる
bool is_part_of_longer(const std::string& key, const Candidate& candidate,
                       const std::map<std::string, Candidate>& candidates) {
    constexpr double kSameSites = 0.7;
    return std::ranges::any_of(candidates, [&](const auto& other) {
        return other.first.size() > key.size() && other.first.contains(key) &&
               static_cast<double>(other.second.sites.size()) >=
                   kSameSites * static_cast<double>(candidate.sites.size());
    });
}

} // namespace

std::optional<double> amount_in(std::string_view metric) {
    const auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto* const first = std::ranges::find_if(metric, is_digit);
    std::string digits;
    const auto* at = first;
    for (; at != metric.end() && (is_digit(*at) || *at == ',' || *at == '.'); ++at)
        if (*at != ',') digits += *at;
    double amount = 0;
    const char* const end = digits.data() + digits.size();
    if (digits.empty() || std::from_chars(digits.data(), end, amount).ec != std::errc{})
        return std::nullopt;
    const std::string_view rest(at, metric.end());
    const auto* const unit = std::ranges::find_if(
        kUnits, [&](const UnitView& candidate) { return rest.starts_with(candidate.text); });
    return unit == kUnits.end() ? amount : amount * unit->scale;
}

ListedDay::ListedDay(std::span<const ListedEntry> entries, WordSet common_words)
    : common_words_(std::move(common_words)) {
    lines_.reserve(entries.size());
    for (const ListedEntry& entry : entries) {
        lines_.push_back({.entry = entry,
                          .key = trend::trend_key(entry.title),
                          .text = HeadlineText(entry.title)});
    }
}

bool ListedDay::has_topic(const TopicName& name) const {
    return std::ranges::any_of(lines_, [&](const Line& line) {
        return line.key == name.key() || (!line.entry.is_name && line.text.has(name));
    });
}

std::vector<Topic> ListedDay::topics() const {
    std::vector<Topic> topics;
    for (const auto& [key, title] : names()) topics.push_back(topic_of(TopicName(key), title));
    return topics;
}

NameTitles ListedDay::names() const {
    NameTitles names;
    for (const Line& line : lines_)
        if (line.entry.is_name && !line.key.empty()) names.try_emplace(line.key, line.entry.title);
    add_terms(names);
    return names;
}

void ListedDay::add_terms(NameTitles& names) const {
    std::map<std::string, Candidate> candidates;
    for (const Line& line : lines_) {
        if (line.entry.is_name) continue;
        for (Term& term : terms_in(line.entry.title))
            if (!common_words_.contains(term.key))
                candidates.try_emplace(std::move(term.key), Candidate{std::move(term.text), {}});
    }
    for (auto& [key, candidate] : candidates) candidate.sites = sites_with(TopicName(key));
    std::erase_if(candidates,
                  [](const auto& entry) { return entry.second.sites.size() < kMinSitesForTerm; });
    for (const auto& [key, candidate] : candidates)
        if (!is_part_of_longer(key, candidate, candidates)) names.try_emplace(key, candidate.title);
}

std::set<std::string_view> ListedDay::sites_with(const TopicName& name) const {
    std::set<std::string_view> sites;
    for (const Line& line : lines_)
        if (!line.entry.is_name && line.text.has(name)) sites.insert(line.entry.site);
    return sites;
}

Topic ListedDay::topic_of(const TopicName& name, const std::string& title) const {
    Topic topic{.key = name.key(), .title = title, .source_ids = {}, .amounts = {}};
    std::set<std::string_view> sites;
    for (const Line& line : lines_) {
        const ListedEntry& entry = line.entry;
        const bool is_same_name = line.key == name.key();
        if (!is_same_name && (entry.is_name || !line.text.has(name))) continue;
        if (topic.best_rank == 0 || entry.rank < topic.best_rank) {
            topic.best_rank = entry.rank;
            topic.genre = entry.genre;
        }
        sites.insert(entry.site);
        topic.source_ids.insert(entry.source_id);
        if (is_same_name && entry.is_name && entry.amount && *entry.amount > 0)
            topic.amounts.try_emplace(entry.source_id, *entry.amount);
    }
    topic.site_count = sites.size();
    return topic;
}

} // namespace tendentia::analysis
