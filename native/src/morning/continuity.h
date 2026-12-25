// Domain: trend-analysis
#pragma once
// 日をまたいで同じ話題が続いたか、分野をまたいで同じ話題が出たかを、語の重なりで決める
#include "morning/insertion_map.h"
#include "morning/report_terms.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

struct TopicEntry {
    std::string key; // "2026-12-16#03"
    std::string date;
    std::int64_t number = 0;
    std::string genre;
    std::optional<std::string> topic; // 未取得なら無い
    std::string attention;
    Terms terms;
};

// 比べる語から外す語
struct TermFilters {
    InsertionMap<InsertionMap<std::int64_t>> fixtures; // 分野ごとの常連の語と、出た日数
    std::set<std::string, std::less<>> generic;        // どこにでも出る weak の語
};
[[nodiscard]] TermFilters find_filters(std::span<const TopicEntry> entries);
[[nodiscard]] Terms usable_terms(const TopicEntry& entry, const TermFilters& filters);
// 同じ話題とみなせるなら、重なった語。みなせなければ空
[[nodiscard]] std::vector<std::string> shared_terms(const Terms& a, const Terms& b);

struct TopicLink {
    std::string from;
    std::string to;
    bool is_same_genre = false;
    std::vector<std::string> terms;
};

struct TopicThread {
    std::vector<std::string> label; // よく重なった語を 3 つまで
    std::vector<std::string> days;  // 出た日。早い順
    std::vector<std::string> genres;
    std::vector<const TopicEntry*> entries; // キーの順
};

struct TopicLinks {
    std::vector<TopicLink> links;
    std::vector<TopicThread> threads; // 長く続いた順
};
// 返り値は entries を指す
[[nodiscard]] TopicLinks link_topics(std::span<const TopicEntry> entries,
                                     const TermFilters& filters);

enum class CellState : std::uint8_t { New, Continued, Missing };
struct GenreDay {
    std::string date;
    std::string genre;
    CellState state = CellState::New;
    std::int64_t streak = 0; // 同じ分野で続いた日数。未取得なら 0
    std::optional<std::string> topic;
};
[[nodiscard]] std::vector<GenreDay> genre_days(std::span<const TopicEntry> entries,
                                               std::span<const TopicLink> links);

} // namespace tendentia::morning
