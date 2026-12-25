// Domain: trend-analysis
#pragma once
// 解析を受け持つスレッド。巡回のたびではなく、1 日に 1 回だけ進む。本社 (collector) だけで動かす
#include "analysis/outlook.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace tendentia::analysis {

struct WorkerOptions {
    std::filesystem::path data_dir;                         // このスレッドだけの接続を開く
    std::function<void(const std::string& message)> report; // 失敗を知らせる先
    std::chrono::milliseconds first_check{30'000};
    std::chrono::milliseconds check_interval{10 * 60'000};
    std::function<support::UtcTime()> clock = support::current_time;
};

// Thread-safety: thread-safe (latest は、どのスレッドから呼んでもよい)
class AnalysisWorker {
public:
    explicit AnalysisWorker(WorkerOptions options); // DB を開けなければ例外
    ~AnalysisWorker();                              // 進めている 1 日分が終わるのを待つ
    AnalysisWorker(const AnalysisWorker&) = delete;
    AnalysisWorker& operator=(const AnalysisWorker&) = delete;

    // まだ 1 日も記録が無ければ空
    [[nodiscard]] std::shared_ptr<const Outlook> latest() const;
    // 証拠が増えたときに呼ぶ。少しあとに、見通しを読み直す
    void refresh();

private:
    void run(lapilli::sqlite::Database& trends, lapilli::sqlite::Database& analysis,
             const std::stop_token& stop);
    void publish(lapilli::sqlite::Database& analysis);

    WorkerOptions options_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::shared_ptr<const Outlook> latest_;
    bool needs_refresh_ = false;
    std::jthread thread_; // 最後に置く。ほかのメンバを使うので、先に止まる
};

} // namespace tendentia::analysis
