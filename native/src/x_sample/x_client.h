// Domain: trend-analysis
#pragma once
// X の公式 API (v2、使った分だけ払う契約)。直近 7 日の件数と検索だけを使う
#include "support/environment.h"
#include "x_sample/post_source.h"

#include <portus/json.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <string_view>

namespace tendentia::x_sample {

inline constexpr std::string_view kKeyVariable = "TENDENTIA_X_BEARER_TOKEN";
// 鍵が無いか、鍵の形でなければ、画面に出す理由を失敗として返す
[[nodiscard]] support::Expected<std::string> read_x_key(
    const support::EnvironmentLookup& environment);

struct XAccess {
    std::string key; // ログにも画面にも出さない
    std::string url = "https://api.x.com";
};

// Thread-safety: thread-safe
class XClient final : public PostSource {
public:
    XClient(XAccess access, std::shared_ptr<const std::atomic<bool>> cancel);

    [[nodiscard]] support::Expected<PostCounts> count_posts(const std::string& query,
                                                            support::UtcTime until) override;
    [[nodiscard]] support::Expected<std::vector<SampledPost>> sample_posts(const std::string& query,
                                                                           const TimeSpan& span,
                                                                           int size) override;

private:
    [[nodiscard]] support::Expected<portus::Json> get(const std::string& target) const;

    XAccess access_;
    std::shared_ptr<const std::atomic<bool>> cancel_;
};

// 話題の名前を含む、日本語の、再投稿でない投稿
[[nodiscard]] std::string topic_query(std::string_view title);
// ふだんの標本。どの話題にも寄らないように、よく使う言葉で広く取る
[[nodiscard]] std::string usual_query();

// 応答の読み取り。投稿の本文は見ない
[[nodiscard]] support::Expected<PostCounts> read_counts(const portus::Json& answer,
                                                        support::UtcTime until);
[[nodiscard]] support::Expected<std::vector<SampledPost>> read_posts(const portus::Json& answer);

} // namespace tendentia::x_sample
