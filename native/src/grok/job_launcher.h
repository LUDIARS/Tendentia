// Domain: trend-analysis
#pragma once
// 委託を起こす口。だれが Grok を起こし、どう本人だと確かめるかは、この向こうに閉じ込める
#include "grok/grok_job.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace tendentia::grok {

enum class RunState : std::uint8_t {
    Waiting, // 順番待ちか、起こしている途中
    Running,
    Completed, // 結果のファイルがある
    Failed,
    Refused, // 要求が受け付けられない。頼み直しても変わらない
};

struct RunStatus {
    RunState state = RunState::Waiting;
    std::string error; // Failed と Refused の理由。英字の名前だけで、画面に出してよい
};

struct LaunchRequest {
    const JobRequest& job;
    std::string request_key;
    std::filesystem::path work_dir;  // ある絶対パス
    std::filesystem::path save_path; // work_dir の中の、まだ無い .json
};

class GrokJobLauncher {
public:
    GrokJobLauncher() = default;
    GrokJobLauncher(const GrokJobLauncher&) = delete;
    GrokJobLauncher& operator=(const GrokJobLauncher&) = delete;
    virtual ~GrokJobLauncher() = default;

    // 同じ request_key なら 2 つ目は起こさず、最初の委託の今の状態を返す。届かなければ失敗
    [[nodiscard]] virtual support::Expected<RunStatus> launch(const LaunchRequest& request) = 0;
    // 動き始めた時刻。順番待ちなら nullopt。届かなければ失敗
    [[nodiscard]] virtual support::Expected<std::optional<support::UtcTime>> started_at(
        const std::string& request_key) = 0;
    // 待つのをやめた委託を閉じ、実行の枠を空ける。もう終わっていれば何も起きない
    virtual void close(const std::string& request_key) = 0;
};

} // namespace tendentia::grok
