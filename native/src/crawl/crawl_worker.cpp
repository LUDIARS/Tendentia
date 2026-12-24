// Domain: trend-crawler
#include "crawl/crawl_worker.h"

#include "store/database.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <exception>
#include <utility>

namespace tendentia::crawl {
namespace {

std::string failed_sources(const std::vector<SourceFailure>& failures) {
    std::string text = std::to_string(failures.size()) + " source(s) failed: ";
    for (const SourceFailure& failure : failures) {
        if (&failure != failures.data()) text += ", ";
        text += failure.source_id;
    }
    return text;
}

} // namespace

CrawlWorker::CrawlWorker(WorkerOptions options)
    : options_(std::move(options)),
      thread_([this, database = store::open_database(options_.data_dir)](
                  const std::stop_token& stop) mutable { run(database, stop); }) {}

CrawlWorker::~CrawlWorker() { stop(); }

void CrawlWorker::stop() {
    cancel_->store(true);
    thread_.request_stop();
}

std::optional<std::future<CrawlWorker::Result>> CrawlWorker::request(
    std::optional<std::string> only_source_id) {
    Job job{.only_source_id = std::move(only_source_id), .done = {}};
    std::future<Result> result = job.done.get_future();
    {
        const std::scoped_lock lock(mutex_);
        if (is_busy_) return std::nullopt;
        is_busy_ = true;
        job_ = std::move(job);
    }
    wake_.notify_all();
    return result;
}

bool CrawlWorker::is_busy() const {
    const std::scoped_lock lock(mutex_);
    return is_busy_;
}

bool CrawlWorker::begin() {
    const std::scoped_lock lock(mutex_);
    if (is_busy_) return false;
    is_busy_ = true;
    return true;
}

void CrawlWorker::end() {
    const std::scoped_lock lock(mutex_);
    is_busy_ = false;
}

void CrawlWorker::run(lapilli::sqlite::Database& database, const std::stop_token& stop) {
    auto next_check = std::chrono::steady_clock::now() + options_.first_check;
    while (!stop.stop_requested()) {
        std::optional<Job> job;
        {
            std::unique_lock lock(mutex_);
            const auto has_job = [this] { return job_.has_value(); };
            if (options_.is_scheduled) {
                wake_.wait_until(lock, stop, next_check, has_job);
            } else {
                wake_.wait(lock, stop, has_job);
            }
            job = std::exchange(job_, std::nullopt);
        }
        if (job) {
            run_job(database, stop, *std::move(job));
        } else if (options_.is_scheduled && std::chrono::steady_clock::now() >= next_check) {
            next_check = std::chrono::steady_clock::now() + options_.check_interval;
            check_schedule(database, stop);
        }
    }
    refuse_jobs();
}

// 始める前に止まった頼みを捨てる (待っている側には broken_promise が届く)
void CrawlWorker::refuse_jobs() {
    const std::scoped_lock lock(mutex_);
    is_busy_ = true;
    job_.reset();
}

void CrawlWorker::run_job(lapilli::sqlite::Database& database, const std::stop_token& stop,
                          Job job) {
    Result result =
        crawl(database, stop,
              {.now = support::current_time(), .only_source_id = std::move(job.only_source_id)});
    // 応答を組み立てる側が is_busy() を見るので、結果を渡す前に空ける
    end();
    job.done.set_value(std::move(result));
}

void CrawlWorker::check_schedule(lapilli::sqlite::Database& database, const std::stop_token& stop) {
    try {
        const support::UtcTime now = support::current_time();
        const auto config = trend_store::load_crawler_config(database);
        if (!config) return options_.report("crawl failed: " + config.error().message);
        if (!is_crawl_due(*config, trend_store::last_crawled_at(database), now, last_attempt_))
            return;
        if (!begin()) return;
        last_attempt_ = now;
        const Result result = crawl(database, stop, {.now = now, .only_source_id = std::nullopt});
        end();
        if (stop.stop_requested()) return;
        if (!result) {
            options_.report("crawl failed: " + result.error().message);
        } else if (!result->failed.empty()) {
            options_.report(failed_sources(result->failed));
        }
    } catch (const std::exception& error) {
        options_.report(std::string("crawl failed: ") + error.what());
    }
}

CrawlWorker::Result CrawlWorker::crawl(lapilli::sqlite::Database& database,
                                       const std::stop_token& stop, CrawlRequest request) {
    HostPacer pacer(
        [this, &stop](std::chrono::milliseconds wait) {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, stop, wait, [] { return false; });
            return !stop.stop_requested();
        },
        std::chrono::steady_clock::now, options_.host_gap);
    try {
        return crawl_trends(database, request, options_.make_fetcher(cancel_), pacer);
    } catch (const std::exception& error) {
        return support::failure(error.what());
    }
}

} // namespace tendentia::crawl
