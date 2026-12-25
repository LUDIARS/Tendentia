// Domain: trend-analysis
#include "x_sample/estimate.h"

namespace tendentia::x_sample {

TopicEstimate estimate_topic(const TopicMaterial& topic, const Tally& usual) {
    TopicEstimate estimate{.counts = topic.counts,
                           .sampled_people = topic.followed.authors.authors,
                           .ages = std::nullopt,
                           .age_shortage = {},
                           .groups = {},
                           .speaking = std::nullopt,
                           .speaking_shortage = {}};
    if (auto ages = audience::age_mix(topic.followed.ages, usual.ages))
        estimate.ages = std::move(ages).value();
    else
        estimate.age_shortage = ages.error().message;
    for (const Group group : all_groups()) {
        const auto lift = audience::group_lift(topic.followed.group(group), usual.group(group));
        if (lift) estimate.groups.push_back({.group = group, .lift = *lift});
    }
    if (!topic.counts) {
        estimate.speaking_shortage = "投稿の件数がまだ無い";
        return estimate;
    }
    const auto speaking = audience::people_speaking(topic.counts->last_day, topic.today.authors);
    if (speaking)
        estimate.speaking = *speaking;
    else
        estimate.speaking_shortage = speaking.error().message;
    return estimate;
}

} // namespace tendentia::x_sample
