// Domain: trend-analysis
#pragma once
// 年代や層ごとの話題の一覧を前日と比べて、続いた話題と入れ替わった話題を分ける。
// 出すのは、人が照合して短い文に直した見出しだけ。もとの見出しは、比べるためにだけ使う
#include "support/expected.h"

#include <portus/json.hpp>

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::morning {

// 片方の日だけに出た話題へ添える、人が書いた注意
struct TopicNote {
    std::string date;
    std::string audience;     // 空なら、どの層にも
    std::string topic_prefix; // 空なら、どの話題にも
    std::string text;
};

struct ReviewedTopics {
    std::map<std::string, std::string, std::less<>> summary_of; // 見出し → 出してよい文
    std::vector<TopicNote> notes;
};
// {"topics": [["見出し", "文"], …], "notes": [{"date", "audience"?, "topicPrefix"?, "text"}]}
[[nodiscard]] support::Expected<ReviewedTopics> read_reviewed_topics(const portus::Json& written);

struct AudienceTopic {
    std::string audience; // youth / game / housewife / senior
    std::string topic;
    std::string summary;
};
// 1 日分の一覧。照合していない見出しや、同じ層に同じ文が 2 つあれば失敗
[[nodiscard]] support::Expected<std::vector<AudienceTopic>> read_audience_topics(
    const portus::Json& written, std::string_view date, const ReviewedTopics& reviewed);

struct AudienceComparison {
    std::string date;
    std::vector<AudienceTopic> today;
    std::optional<std::vector<AudienceTopic>> yesterday; // 前日の一覧が無ければ無い
    std::set<std::string, std::less<>> morning_topics;   // 朝の報告 (別の系列) に出た見出し
};

struct AudienceMove {
    std::string audience;
    std::string summary;
    std::string movement; // kMovements のどれか
    std::string note;
};
inline constexpr std::string_view kMovements[] = {"continued", "new", "dropped", "different-series",
                                                  "unknown"};
[[nodiscard]] std::vector<AudienceMove> compare_audiences(const AudienceComparison& comparison,
                                                          const ReviewedTopics& reviewed);

// アカウント名、URL、長い番号、反応の数。どれも外へ出さない
[[nodiscard]] bool has_unsafe_text(std::string_view text);

} // namespace tendentia::morning
