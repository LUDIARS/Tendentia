// Domain: trend-crawler
#include "replica/puller.h"

#include "store/database.h"
#include "trend_store/clicks.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <portus/net.hpp>

#include <exception>
#include <utility>

namespace tendentia::replica {
namespace {

// 1 回に取りに行くページの上限 (初めての写しでも、200 × 50 = 1 万回分の取得まで)
constexpr int kMaxPages = 50;

support::Expected<portus::Json> fetch_page(const std::string& url,
                                           std::shared_ptr<const std::atomic<bool>> cancel) {
    constexpr int kOk = 200;
    constexpr int kTimeoutMs = 30'000;
    constexpr std::size_t kMaxBytes = std::size_t{64} * 1024 * 1024;
    portus::FetchRequest request;
    request.headers = {{"accept", "application/json"}};
    request.timeout_ms = kTimeoutMs;
    request.max_response_bytes = kMaxBytes;
    request.cancel = std::move(cancel);
    try {
        const portus::FetchResponse response = portus::fetch(url, request);
        if (response.status != kOk) {
            return support::failure("本社の Tendentia が HTTP " + std::to_string(response.status) +
                                    " を返しました");
        }
        return portus::Json::parse(response.body);
    } catch (const std::exception& error) { // FetchError か JsonError
        return support::failure(error.what());
    }
}

} // namespace

PageFetcher http_pages(std::shared_ptr<const std::atomic<bool>> cancel) {
    return [cancel = std::move(cancel)](const std::string& url) { return fetch_page(url, cancel); };
}

support::Expected<PullResult> pull_from_upstream(lapilli::sqlite::Database& database,
                                                 const std::string& upstream_url,
                                                 support::UtcTime now, const PageFetcher& fetch) {
    PullResult result;
    std::int64_t cursor = local_cursor(database);
    bool has_more = true;
    while (has_more && result.pages < kMaxPages) {
        const auto written =
            fetch(upstream_url + "/api/sync/export?after=" + std::to_string(cursor));
        if (!written) return support::Unexpected(written.error());
        const support::Expected<SyncPage> page = read_sync_page(*written);
        if (!page) return support::Unexpected(page.error());
        const AppliedCount applied = apply_sync_page(database, *page);
        ++result.pages;
        result.applied.snapshots += applied.snapshots;
        result.applied.items += applied.items;
        has_more = page->has_more && page->cursor > cursor; // 位置が進まない相手に、頼み続けない
        if (page->cursor > cursor) save_local_cursor(database, page->cursor);
        cursor = page->cursor;
    }
    const auto config = trend_store::load_crawler_config(database);
    if (!config) return support::Unexpected(config.error());
    trend_store::prune_snapshots_before(
        database, support::iso_text(now - std::chrono::days(config->retention_days)));
    // viewer は巡回しないので、ログインした人の開いた記録の古い分もここで消す
    trend_store::prune_user_clicks_before(database,
                                          support::iso_text(now - trend_store::kClickWindow));
    return result;
}

ReplicaPuller::ReplicaPuller(PullerOptions options)
    : options_(std::move(options)),
      thread_([this, database = store::open_database(options_.data_dir)](
                  const std::stop_token& stop) mutable { run(database, stop); }) {}

ReplicaPuller::~ReplicaPuller() {
    cancel_->store(true);
    thread_.request_stop();
}

void ReplicaPuller::run(lapilli::sqlite::Database& database, const std::stop_token& stop) {
    const PageFetcher fetch = options_.make_fetcher(cancel_);
    std::chrono::milliseconds wait = options_.first_pull;
    while (true) {
        {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, stop, wait, [] { return false; });
        }
        if (stop.stop_requested()) return;
        wait = options_.interval;
        try {
            const auto result =
                pull_from_upstream(database, options_.upstream_url, support::current_time(), fetch);
            if (!stop.stop_requested()) options_.report(result);
        } catch (const std::exception& error) { // lapilli::sqlite::Error など
            options_.report(support::failure(error.what()));
        }
    }
}

} // namespace tendentia::replica
