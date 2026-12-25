// Domain: trend-analysis
#pragma once
// X から取る口。鍵や契約の形は、この向こうに閉じ込める
#include "support/expected.h"
#include "support/utc_time.h"

#include <cstdint>
#include <string>
#include <vector>

namespace tendentia::x_sample {

struct TimeSpan {
    support::UtcTime from{};
    support::UtcTime until{};
};

// 標本の 1 件。メモリの中だけで使い、件数に足したら捨てる。投稿の本文は受け取らない
struct SampledPost {
    std::string author; // 同じ人かを見分けるためだけの番号
    std::string profile;
};

struct PostCounts {
    std::int64_t last_day = 0;   // 直近の 24 時間
    std::int64_t day_before = 0; // その前の 24 時間
};

class PostSource {
public:
    PostSource() = default;
    PostSource(const PostSource&) = delete;
    PostSource& operator=(const PostSource&) = delete;
    virtual ~PostSource() = default;

    // until までの 48 時間。until は毎時ちょうどにする
    [[nodiscard]] virtual support::Expected<PostCounts> count_posts(const std::string& query,
                                                                    support::UtcTime until) = 0;
    // 新しい順に、多くても size 件 (10〜100)。失敗の理由は、鍵も宛先も含まない
    [[nodiscard]] virtual support::Expected<std::vector<SampledPost>> sample_posts(
        const std::string& query, const TimeSpan& span, int size) = 0;
};

} // namespace tendentia::x_sample
