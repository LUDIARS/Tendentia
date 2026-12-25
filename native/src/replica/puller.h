// Domain: trend-crawler
#pragma once
// viewer 側: collector の GET /api/sync/export を、続きが無くなるまで取りに行く
#include "replica/sync_import.h"
#include "support/expected.h"
#include "support/utc_time.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace tendentia::replica {

// 書き出しの 1 ページを取る。HTTP の失敗と、JSON でない応答は失敗
using PageFetcher = std::function<support::Expected<portus::Json>(const std::string& url)>;
[[nodiscard]] PageFetcher http_pages(std::shared_ptr<const std::atomic<bool>> cancel);

struct PullResult {
    int pages = 0;
    AppliedCount applied;
};
// 取り込んだあと、写した設定の保つ日数より古い履歴と、古い開いた記録を消す。途中で失敗しても、入れた分は残る
[[nodiscard]] support::Expected<PullResult> pull_from_upstream(lapilli::sqlite::Database& database,
                                                               const std::string& upstream_url,
                                                               support::UtcTime now,
                                                               const PageFetcher& fetch);

struct PullerOptions {
    std::filesystem::path data_dir; // このスレッドだけの接続を開く
    std::string upstream_url;
    std::function<PageFetcher(std::shared_ptr<const std::atomic<bool>> cancel)> make_fetcher =
        http_pages;
    std::function<void(const support::Expected<PullResult>& result)> report; // 1 回終わるごと
    std::chrono::milliseconds first_pull{5'000};
    std::chrono::milliseconds interval{10 * 60'000};
};

// 決まった間隔で取りに行くスレッド。失敗しても次の回でまた試す (画面は、持っている分を出し続ける)
// Thread-safety: thread-compatible (options.report は、このスレッドから呼ばれる)
class ReplicaPuller {
public:
    explicit ReplicaPuller(PullerOptions options); // DB を開けなければ例外
    ~ReplicaPuller();                              // 動いている取得を打ち切り、終わるのを待つ
    ReplicaPuller(const ReplicaPuller&) = delete;
    ReplicaPuller& operator=(const ReplicaPuller&) = delete;

private:
    void run(lapilli::sqlite::Database& database, const std::stop_token& stop);

    PullerOptions options_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::jthread thread_; // 最後に置く。ほかのメンバを使うので、先に止まる
};

} // namespace tendentia::replica
