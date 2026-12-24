// Domain: trend-analysis
#pragma once
// Grok の仕事 1 つを頼み、終わるのを待って答えの JSON を受け取る
//   ここで確かめるのは「JSON のオブジェクト 1
//   つ」であることだけ。中身を使ってよいかは、仕事ごとの検査が決める
#include "grok/job_launcher.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <portus/json.hpp>

#include <chrono>
#include <filesystem>
#include <functional>

namespace tendentia::grok {

struct RunLimits {
    std::chrono::milliseconds check_interval{10'000};
    std::chrono::minutes answer_within{15}; // 動き始めてから。順番待ちは数えない
    std::chrono::hours queue_within{3};     // 頼んでから動き始めるまで
    int attempts = 2;                       // 失敗したら 1 回だけやり直す
    int unreachable_checks = 6;             // Concordia に続けて届かないとき、あきらめるまで
};

struct RunEnvironment {
    std::filesystem::path work_dir; // 委託だけが使うフォルダ。無ければ作る
    // その時間だけ待つ。サービスが止まるなら、すぐに false を返す
    std::function<bool(std::chrono::milliseconds)> wait;
    std::function<support::UtcTime()> clock = support::current_time;
};

// 止められたときは失敗を返し、委託は閉じない。次に同じ仕事を頼むと、その続きを受け取る
[[nodiscard]] support::Expected<portus::Json> run_job(GrokJobLauncher& launcher,
                                                      const JobRequest& request,
                                                      const RunEnvironment& environment,
                                                      const RunLimits& limits = {});

} // namespace tendentia::grok
