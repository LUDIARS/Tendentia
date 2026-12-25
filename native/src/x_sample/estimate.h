// Domain: trend-analysis
#pragma once
// 標本と件数から、話題ごとの年代、グループ、声を出した人を見積もる。画面に出す形
#include "audience/age_mix.h"
#include "audience/head_count.h"
#include "x_sample/post_source.h"
#include "x_sample/tally.h"

#include <optional>
#include <string>
#include <vector>

namespace tendentia::x_sample {

struct GroupLift {
    Group group = Group::Student;
    audience::Range lift; // ふだんの何倍か
};

struct TopicEstimate {
    std::optional<PostCounts> counts;
    std::int64_t sampled_people = 0;
    std::optional<audience::AgeMix> ages;
    std::string age_shortage; // 年代を出せない理由。出せたら空
    std::vector<GroupLift> groups;
    std::optional<audience::Range> speaking; // 声を出した人
    std::string speaking_shortage;
};

struct TopicMaterial {
    std::optional<PostCounts> counts;
    Tally today;    // 件数と同じ 24 時間の標本
    Tally followed; // 今日と、続けて見た前の日の標本
};
[[nodiscard]] TopicEstimate estimate_topic(const TopicMaterial& topic, const Tally& usual);

} // namespace tendentia::x_sample
