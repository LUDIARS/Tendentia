// Domain: trend-analysis
#include "audience/head_count.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace tendentia::audience {

support::Expected<Range> people_speaking(std::int64_t post_count, const SampleAuthors& sample) {
    if (sample.posts < kMinSamplePosts) {
        return support::failure(
            std::format("標本の投稿が {} 件で、{} 件に足りない", sample.posts, kMinSamplePosts));
    }
    // 1 組も当たらなくても、3 組までは偶然で説明できる (95%)
    constexpr double kFewestPairs = 3;
    const auto posts = static_cast<double>(sample.posts);
    const auto total = static_cast<double>(std::max(post_count, sample.posts));
    const double most = total * static_cast<double>(sample.authors) / posts;
    const double pairs = posts * (posts - 1) / 2;
    const double same = std::max(static_cast<double>(sample.same_author_pairs), kFewestPairs);
    const double fewest =
        std::clamp(pairs / same, static_cast<double>(sample.authors), std::max(most, 1.0));
    return Range{.value = std::sqrt(fewest * most), .low = fewest, .high = most};
}

support::Expected<Range> people_seeing(const Range& speaking, std::span<const SpeakingRate> rates) {
    if (rates.empty()) return support::failure("見た人のうち声を出す人の割合が、まだ分からない");
    const double low = std::ranges::min(rates, {}, &SpeakingRate::low).low;
    const double high = std::ranges::max(rates, {}, &SpeakingRate::high).high;
    if (low <= 0 || high > 1) return support::failure("声を出す人の割合が、0 から 1 の間に無い");
    return Range{.value = speaking.value / std::sqrt(low * high),
                 .low = speaking.low / high,
                 .high = speaking.high / low};
}

Confidence confidence_of(const Range& range, int source_count) {
    if (range.low <= 0) return Confidence::Low;
    const double spread = range.high / range.low;
    if (source_count >= 2 && spread <= 3) return Confidence::High;
    return spread <= 10 ? Confidence::Middle : Confidence::Low;
}

std::string_view confidence_label(Confidence confidence) {
    switch (confidence) {
        case Confidence::High: return "高い";
        case Confidence::Middle: return "中くらい";
        case Confidence::Low: return "低い";
    }
    return "";
}

} // namespace tendentia::audience
