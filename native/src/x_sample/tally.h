// Domain: trend-analysis
#pragma once
// 標本を件数に変える。ここより先へは、だれが何を書いたかは伝わらない
#include "audience/age_mix.h"
#include "audience/head_count.h"
#include "x_sample/post_source.h"
#include "x_sample/profile_words.h"

#include <portus/json.hpp>

#include <array>
#include <cstdint>
#include <span>

namespace tendentia::x_sample {

struct Tally {
    audience::SampleAuthors authors;
    audience::AgeCounts ages{};                     // 年代を書いた人
    std::array<std::int64_t, kGroupCount> groups{}; // 立場を書いた人。1 人が 2 つに入ることがある

    // 別の標本を足す。2 つの標本にいる同じ人は、2 人と数える
    void add(const Tally& other);
    [[nodiscard]] audience::GroupCount group(Group group) const;
};

// 同じ人の投稿がいくつあっても、プロフィールは 1 回だけ数える
[[nodiscard]] Tally tally_of(std::span<const SampledPost> posts, int year);

[[nodiscard]] portus::Json to_json(const Tally& tally);
[[nodiscard]] Tally tally_from_json(const portus::Json& written); // to_json の逆

} // namespace tendentia::x_sample
