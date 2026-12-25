// Domain: trend-analysis
#include "morning/continuity.h"

#include "morning/daily_report.h"
#include "morning/report_text.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <ranges>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

using NameSet = std::set<std::string, std::less<>>;

constexpr std::size_t kFixtureMinDays = 4; // 常連かどうかを決めるのに要る、最低の日数

struct Spread {
    NameSet days;
    NameSet genres;
};

NameSet find_generic(std::span<const TopicEntry> entries) {
    constexpr std::size_t kManyGenres = 3;
    constexpr double kManyDaysShare = 0.4;
    NameSet all_days;
    std::map<std::string, Spread, std::less<>> spread;
    for (const TopicEntry& entry : entries) {
        all_days.insert(entry.date);
        for (const std::string& term : entry.terms.weak) {
            spread[term].days.insert(entry.date);
            spread[term].genres.insert(entry.genre);
        }
    }
    NameSet generic;
    for (const auto& [term, seen] : spread) {
        const double share =
            static_cast<double>(seen.days.size()) / static_cast<double>(all_days.size());
        const bool is_daily = seen.days.size() >= kFixtureMinDays && share >= kManyDaysShare;
        if (seen.genres.size() >= kManyGenres || is_daily) generic.insert(term);
    }
    return generic;
}

struct GenreWord {
    std::string genre;
    std::string term;
    NameSet days;
};

InsertionMap<InsertionMap<std::int64_t>> find_fixtures(std::span<const TopicEntry> entries) {
    constexpr double kFixtureShare = 0.25; // 1 つの分野で、4 日に 1 日以上
    std::map<std::string, NameSet, std::less<>> days_of;
    InsertionMap<GenreWord> words;
    for (const TopicEntry& entry : entries) {
        days_of[entry.genre].insert(entry.date);
        for (const std::vector<std::string>* terms : {&entry.terms.strong, &entry.terms.weak}) {
            for (const std::string& term : *terms) {
                GenreWord& word = words.at_or_new(entry.genre + '\n' + term);
                word.genre = entry.genre;
                word.term = term;
                word.days.insert(entry.date);
            }
        }
    }
    InsertionMap<InsertionMap<std::int64_t>> fixtures;
    for (const auto& item : words.items()) {
        const GenreWord& word = item.value;
        const std::size_t total = days_of[word.genre].size();
        const double share = static_cast<double>(word.days.size()) / static_cast<double>(total);
        if (total >= kFixtureMinDays && share >= kFixtureShare)
            fixtures.at_or_new(word.genre).at_or_new(word.term) = std::ssize(word.days);
    }
    return fixtures;
}

std::vector<std::string> common(const std::vector<std::string>& a,
                                const std::vector<std::string>& b) {
    std::vector<std::string> both;
    std::ranges::copy_if(a, std::back_inserter(both),
                         [&b](const std::string& term) { return std::ranges::contains(b, term); });
    return both;
}

// つながった話題を、1 つのまとまりにする (union-find)
class Groups {
public:
    explicit Groups(std::size_t count) : parent_(count) { std::ranges::iota(parent_, 0); }

    [[nodiscard]] std::size_t root_of(std::size_t index) const {
        while (parent_[index] != index) index = parent_[index];
        return index;
    }
    void join(std::size_t a, std::size_t b) { parent_[root_of(a)] = root_of(b); }

private:
    std::vector<std::size_t> parent_;
};

std::vector<std::string> label_of(const NameSet& keys, std::span<const TopicLink> links) {
    constexpr std::size_t kMaxWords = 3;
    InsertionMap<std::int64_t> counts;
    for (const TopicLink& link : links) {
        if (!keys.contains(link.from)) continue;
        for (const std::string& term : link.terms) ++counts.at_or_new(term);
    }
    auto words = counts.items();
    std::ranges::stable_sort(words, std::greater{}, [](const auto& word) {
        return std::pair(word.value, js_length(word.key));
    });
    std::vector<std::string> label;
    for (const auto& word : words | std::views::take(kMaxWords)) label.push_back(word.key);
    return label;
}

TopicThread describe(std::vector<const TopicEntry*> members, std::span<const TopicLink> links) {
    NameSet keys;
    NameSet days;
    TopicThread thread;
    for (const TopicEntry* entry : members) {
        keys.insert(entry->key);
        days.insert(entry->date);
        if (!std::ranges::contains(thread.genres, entry->genre))
            thread.genres.push_back(entry->genre);
    }
    thread.label = label_of(keys, links);
    thread.days.assign(days.begin(), days.end());
    std::ranges::stable_sort(members, {}, [](const TopicEntry* entry) { return entry->key; });
    thread.entries = std::move(members);
    return thread;
}

std::vector<TopicThread> threads_in(std::span<const TopicEntry> entries, const Groups& groups,
                                    std::span<const TopicLink> links) {
    InsertionMap<std::vector<const TopicEntry*>> members;
    for (std::size_t index = 0; index < entries.size(); ++index)
        members.at_or_new(std::to_string(groups.root_of(index))).push_back(&entries[index]);
    std::vector<TopicThread> threads;
    for (const auto& group : members.items()) {
        if (group.value.size() > 1) threads.push_back(describe(group.value, links));
    }
    std::ranges::stable_sort(threads, [](const TopicThread& a, const TopicThread& b) {
        return std::tuple(b.days.size(), b.genres.size(), std::string_view(a.days.front())) <
               std::tuple(a.days.size(), a.genres.size(), std::string_view(b.days.front()));
    });
    return threads;
}

} // namespace

TermFilters find_filters(std::span<const TopicEntry> entries) {
    return {.fixtures = find_fixtures(entries), .generic = find_generic(entries)};
}

Terms usable_terms(const TopicEntry& entry, const TermFilters& filters) {
    Terms usable = entry.terms;
    const InsertionMap<std::int64_t>* const fixtures = filters.fixtures.find(entry.genre);
    const auto is_fixture = [fixtures](const std::string& term) {
        return fixtures != nullptr && fixtures->find(term) != nullptr;
    };
    std::erase_if(usable.strong, is_fixture);
    std::erase_if(usable.weak, [&](const std::string& term) {
        return is_fixture(term) || filters.generic.contains(term);
    });
    return usable;
}

std::vector<std::string> shared_terms(const Terms& a, const Terms& b) {
    std::vector<std::string> strong = common(a.strong, b.strong);
    if (!strong.empty()) return strong;
    std::vector<std::string> weak = common(a.weak, b.weak);
    if (weak.size() < 2) weak.clear();
    return weak;
}

TopicLinks link_topics(std::span<const TopicEntry> entries, const TermFilters& filters) {
    constexpr std::int64_t kMaxGapDays = 2; // 1 日空いても、続きとする
    std::vector<Terms> terms;
    std::vector<std::int64_t> days;
    for (const TopicEntry& entry : entries) {
        terms.push_back(usable_terms(entry, filters));
        days.push_back(day_number(entry.date));
    }
    TopicLinks found;
    Groups groups(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        for (std::size_t j = i + 1; j < entries.size(); ++j) {
            const std::int64_t gap = std::abs(days[i] - days[j]);
            const bool is_same_genre = entries[i].genre == entries[j].genre;
            if (gap > kMaxGapDays || (gap == 0 && is_same_genre)) continue;
            std::vector<std::string> shared = shared_terms(terms[i], terms[j]);
            if (shared.empty()) continue;
            found.links.push_back({.from = entries[i].key,
                                   .to = entries[j].key,
                                   .is_same_genre = is_same_genre,
                                   .terms = std::move(shared)});
            groups.join(i, j);
        }
    }
    found.threads = threads_in(entries, groups, found.links);
    return found;
}

std::vector<GenreDay> genre_days(std::span<const TopicEntry> entries,
                                 std::span<const TopicLink> links) {
    std::map<std::string, std::string, std::less<>> previous_of; // いちばん近い日の、続きの元
    for (const TopicLink& link : links) {
        if (!link.is_same_genre) continue;
        const auto& [earlier, later] = std::minmax(link.from, link.to);
        std::string& previous = previous_of[later];
        previous = std::max(previous, earlier);
    }
    std::vector<const TopicEntry*> sorted;
    for (const TopicEntry& entry : entries) sorted.push_back(&entry);
    std::ranges::stable_sort(sorted, {}, [](const TopicEntry* entry) { return entry->key; });

    std::map<std::string, std::int64_t, std::less<>> streaks;
    std::vector<GenreDay> cells;
    for (const TopicEntry* entry : sorted) {
        GenreDay cell{.date = entry->date,
                      .genre = entry->genre,
                      .state = CellState::Missing,
                      .streak = 0,
                      .topic = entry->topic};
        if (entry->topic) {
            const auto previous = previous_of.find(entry->key);
            const auto before =
                previous == previous_of.end() ? streaks.end() : streaks.find(previous->second);
            cell.streak = previous == previous_of.end() ? 1
                          : before == streaks.end()     ? 2
                                                        : before->second + 1;
            cell.state = cell.streak > 1 ? CellState::Continued : CellState::New;
            streaks[entry->key] = cell.streak;
        }
        cells.push_back(std::move(cell));
    }
    return cells;
}

} // namespace tendentia::morning
