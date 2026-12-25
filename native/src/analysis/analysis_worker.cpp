// Domain: trend-analysis
#include "analysis/analysis_worker.h"

#include "analysis/daily_run.h"
#include "store/database.h"

#include <exception>
#include <optional>
#include <utility>

namespace tendentia::analysis {

AnalysisWorker::AnalysisWorker(WorkerOptions options)
    : options_(std::move(options)),
      thread_([this, trends = store::open_database(options_.data_dir),
               analysis = open_analysis_database(options_.data_dir)](
                  const std::stop_token& stop) mutable { run(trends, analysis, stop); }) {}

AnalysisWorker::~AnalysisWorker() { thread_.request_stop(); }

std::shared_ptr<const Outlook> AnalysisWorker::latest() const {
    const std::scoped_lock lock(mutex_);
    return latest_;
}

void AnalysisWorker::refresh() {
    {
        const std::scoped_lock lock(mutex_);
        needs_refresh_ = true;
    }
    wake_.notify_all();
}

void AnalysisWorker::publish(lapilli::sqlite::Database& analysis) {
    std::optional<Outlook> outlook = read_outlook(analysis);
    if (!outlook) return;
    auto shared = std::make_shared<const Outlook>(*std::move(outlook));
    const std::scoped_lock lock(mutex_);
    latest_ = std::move(shared);
}

void AnalysisWorker::run(lapilli::sqlite::Database& trends, lapilli::sqlite::Database& analysis,
                         const std::stop_token& stop) {
    auto next_check = std::chrono::steady_clock::now() + options_.first_check;
    try {
        publish(analysis); // 起動の前に記録した分は、待たずに見せる
    } catch (const std::exception& error) {
        options_.report(std::string("analysis failed: ") + error.what());
    }
    while (true) {
        bool needs_refresh = false;
        {
            std::unique_lock lock(mutex_);
            wake_.wait_until(lock, stop, next_check, [this] { return needs_refresh_; });
            needs_refresh = std::exchange(needs_refresh_, false);
        }
        if (stop.stop_requested()) return;
        try {
            int days = 0;
            if (std::chrono::steady_clock::now() >= next_check) {
                next_check = std::chrono::steady_clock::now() + options_.check_interval;
                days = run_due_days(trends, analysis, options_.clock(),
                                    [&stop] { return stop.stop_requested(); });
            }
            if (days > 0 || needs_refresh) publish(analysis);
        } catch (const std::exception& error) { // lapilli::sqlite::Error、設定の誤りなど
            options_.report(std::string("analysis failed: ") + error.what());
        }
    }
}

} // namespace tendentia::analysis
