// Domain: trend-analysis
#include "x_sample/tally.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <string_view>

namespace tendentia::x_sample {
namespace {

using portus::Json;

template <std::size_t Size>
Json counts_json(const std::array<std::int64_t, Size>& counts) {
    Json written = Json::array();
    for (const std::int64_t count : counts) written.push_back(count);
    return written;
}

template <std::size_t Size>
std::array<std::int64_t, Size> read_counts(const Json& written) {
    std::array<std::int64_t, Size> counts{};
    const auto& items = written.items();
    for (std::size_t i = 0; i < std::min(Size, items.size()); ++i)
        counts.at(i) = static_cast<std::int64_t>(items.at(i).as_number());
    return counts;
}

} // namespace

void Tally::add(const Tally& other) {
    authors.posts += other.authors.posts;
    authors.authors += other.authors.authors;
    authors.same_author_pairs += other.authors.same_author_pairs;
    std::ranges::transform(ages, other.ages, ages.begin(), std::plus<>());
    std::ranges::transform(groups, other.groups, groups.begin(), std::plus<>());
}

audience::GroupCount Tally::group(Group group) const {
    return {.members = groups.at(static_cast<std::size_t>(group)), .profiles = authors.authors};
}

Tally tally_of(std::span<const SampledPost> posts, int year) {
    Tally tally;
    std::map<std::string_view, std::int64_t> posts_by_author;
    for (const SampledPost& post : posts) {
        ++tally.authors.posts;
        std::int64_t& written = posts_by_author[post.author];
        tally.authors.same_author_pairs += written; // これまでの投稿と 1 組ずつできる
        if (++written > 1) continue;
        ++tally.authors.authors;
        const Declared declared = read_profile(post.profile, year);
        if (declared.age) ++tally.ages.at(static_cast<std::size_t>(*declared.age));
        for (const Group group : all_groups()) {
            const auto place = static_cast<std::size_t>(group);
            tally.groups.at(place) += declared.groups.test(place) ? 1 : 0;
        }
    }
    return tally;
}

Json to_json(const Tally& tally) {
    return Json::object({{"posts", tally.authors.posts},
                         {"authors", tally.authors.authors},
                         {"sameAuthorPairs", tally.authors.same_author_pairs},
                         {"ages", counts_json(tally.ages)},
                         {"groups", counts_json(tally.groups)}});
}

Tally tally_from_json(const Json& written) {
    const auto number = [&](const char* name) {
        return static_cast<std::int64_t>(written.at(name).as_number());
    };
    return {.authors = {.posts = number("posts"),
                        .authors = number("authors"),
                        .same_author_pairs = number("sameAuthorPairs")},
            .ages = read_counts<audience::kAgeBandCount>(written.at("ages")),
            .groups = read_counts<kGroupCount>(written.at("groups"))};
}

} // namespace tendentia::x_sample
