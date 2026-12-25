// Domain: trend-analysis
#pragma once
// X から取るスレッドと、画面のための読み書き。鍵が無ければ、スレッドは作らない
#include "analysis/outlook.h"
#include "x_sample/estimate.h"
#include "x_sample/post_source.h"
#include "x_sample/x_settings.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace tendentia::x_sample {

using CancelFlag = std::shared_ptr<const std::atomic<bool>>;

struct XWorkerOptions {
    std::filesystem::path data_dir;
    std::function<std::shared_ptr<const analysis::Outlook>()> latest_outlook;
    std::function<std::unique_ptr<PostSource>(CancelFlag cancel)> make_source;
    std::function<void(const std::string& message)> report;
    std::chrono::milliseconds check_interval{60'000};
    std::chrono::milliseconds pause{2'000}; // 続けて取るときの間
    std::function<support::UtcTime()> clock = support::current_time;
};

// Thread-safety: thread-safe
class XWorker {
public:
    explicit XWorker(XWorkerOptions options); // DB を開けなければ例外
    ~XWorker();                               // 取っている途中なら打ち切る
    XWorker(const XWorker&) = delete;
    XWorker& operator=(const XWorker&) = delete;

private:
    void run(lapilli::sqlite::Database& analysis, const std::stop_token& stop);

    XWorkerOptions options_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::jthread thread_; // 最後に置く。ほかのメンバを使うので、先に止まる
};

struct XState {
    XSettings settings;
    std::string problem;                         // X につながっていない理由。つながっていれば空
    MicroDollars spent = 0;                      // 今月
    bool is_over_cap = false;                    // 次の 1 回が上限に入らない
    std::string stopped_by;                      // 続けて失敗して今日は止めているなら、最後の理由
    std::int64_t usual_people = 0;               // ふだんの標本の人数
    std::map<std::string, TopicEstimate> topics; // 最新の日の、話題ごと
};
// 呼ぶたびに接続を開くので、どのスレッドからでも使える
class XBoard {
public:
    XBoard(std::filesystem::path data_dir, std::string problem);
    [[nodiscard]] XState read(support::UtcTime now) const;
    void save(const XSettings& settings) const;

private:
    std::filesystem::path data_dir_;
    std::string problem_;
};

} // namespace tendentia::x_sample
