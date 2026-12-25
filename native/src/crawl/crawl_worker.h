// Domain: trend-crawler
#pragma once
// 巡回を受け持つスレッド。手で頼まれた巡回と定期の巡回が重ならないように、1 本で動かす
// Thread-safety: thread-safe (request と is_busy は、どのスレッドから呼んでもよい)
#include "crawl/crawl.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace tendentia::crawl {

struct WorkerOptions {
    std::filesystem::path data_dir; // このスレッドだけの接続を開く
    std::function<SourceFetcher(std::shared_ptr<const std::atomic<bool>> cancel)> make_fetcher;
    std::function<void(const std::string& message)> report; // 定期の巡回の失敗を知らせる先
    std::chrono::milliseconds host_gap = kDefaultHostGap;
    bool is_scheduled = true;                      // false なら、頼まれた巡回だけを動かす
    std::chrono::milliseconds first_check{60'000}; // 起動してから、最初に時刻を見るまで
    std::chrono::milliseconds check_interval{5 * 60'000};
};

class CrawlWorker {
public:
    explicit CrawlWorker(WorkerOptions options); // DB を開けなければ例外
    ~CrawlWorker();                              // stop() して、終わるのを待つ
    CrawlWorker(const CrawlWorker&) = delete;
    CrawlWorker& operator=(const CrawlWorker&) = delete;

    using Result = support::Expected<CrawlResult>;
    // ほかの巡回が動いているか、止めたあとなら nullopt。only_source_id があれば、その取得元だけ
    [[nodiscard]] std::optional<std::future<Result>> request(
        std::optional<std::string> only_source_id);
    [[nodiscard]] bool is_busy() const;
    // 動いている巡回を打ち切り、以後は巡回しない。待っている future には失敗か例外が入る
    void stop();

private:
    struct Job {
        std::optional<std::string> only_source_id;
        std::promise<Result> done;
    };

    void run(lapilli::sqlite::Database& database, const std::stop_token& stop);
    void run_job(lapilli::sqlite::Database& database, const std::stop_token& stop, Job job);
    void check_schedule(lapilli::sqlite::Database& database, const std::stop_token& stop);
    [[nodiscard]] Result crawl(lapilli::sqlite::Database& database, const std::stop_token& stop,
                               CrawlRequest request);
    void refuse_jobs();
    [[nodiscard]] bool begin();
    void end();

    WorkerOptions options_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::optional<Job> job_;
    bool is_busy_ = false;
    support::UtcTime last_attempt_{};
    std::jthread thread_; // 最後に置く。ほかのメンバを使うので、先に止まる
};

} // namespace tendentia::crawl
