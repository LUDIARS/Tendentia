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

void AnalysisWorker::publish(lapilli::sqlite::Database& analysis) {
    std::optional<Outlook> outlook = read_outlook(analysis);
    if (!outlook) return;
    auto shared = std::make_shared<const Outlook>(*std::move(outlook));
    const std::scoped_lock lock(mutex_);
    latest_ = std::move(shared);
}

void AnalysisWorker::run(lapilli::sqlite::Database& trends, lapilli::sqlite::Database& analysis,
                         const std::stop_token& stop) {
    std::chrono::milliseconds wait = options_.first_check;
    try {
        publish(analysis); // 起動の前に記録した分は、待たずに見せる
    } catch (const std::exception& error) {
        options_.report(std::string("analysis failed: ") + error.what());
    }
    while (true) {
        {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, stop, wait, [] { return false; });
        }
        if (stop.stop_requested()) return;
        wait = options_.check_interval;
        try {
            const int days = run_due_days(trends, analysis, options_.clock(),
                                          [&stop] { return stop.stop_requested(); });
            if (days > 0) publish(analysis);
        } catch (const std::exception& error) { // lapilli::sqlite::Error、設定の誤りなど
            options_.report(std::string("analysis failed: ") + error.what());
        }
    }
}

} // namespace tendentia::analysis
