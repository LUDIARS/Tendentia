// Domain: trend-analysis
#include "x_sample/x_worker.h"

#include "analysis/analysis_store.h"
#include "x_sample/x_desk.h"
#include "x_sample/x_store.h"

#include <exception>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace tendentia::x_sample {
namespace {

using analysis::TrendDay;
using lapilli::sqlite::Database;

Database open_database(const std::filesystem::path& data_dir) {
    Database analysis = analysis::open_analysis_database(data_dir);
    ensure_x_tables(analysis);
    return analysis;
}

// キーが空のものは、ふだんの標本
std::map<std::string, TopicEstimate> estimates_on(Database& analysis, TrendDay day,
                                                  const Tally& usual) {
    const std::map<std::string, PostCounts> counts = counts_on(analysis, day);
    const std::map<std::string, Tally> today = tallies_between(analysis, day, day);
    const std::map<std::string, Tally> followed =
        tallies_between(analysis, day - kFollowDays + std::chrono::days(1), day);
    std::map<std::string, TopicMaterial> materials;
    for (const auto& [key, count] : counts) materials[key].counts = count;
    for (const auto& [key, tally] : today) {
        if (key.empty()) continue;
        materials[key].today = tally;
        materials[key].followed = followed.at(key);
    }
    std::map<std::string, TopicEstimate> estimates;
    for (const auto& [key, material] : materials)
        estimates.emplace(key, estimate_topic(material, usual));
    return estimates;
}

} // namespace

XWorker::XWorker(XWorkerOptions options)
    : options_(std::move(options)),
      thread_([this, analysis = open_database(options_.data_dir)](
                  const std::stop_token& stop) mutable { run(analysis, stop); }) {}

XWorker::~XWorker() {
    cancel_->store(true);
    thread_.request_stop();
}

void XWorker::run(Database& analysis, const std::stop_token& stop) {
    const std::unique_ptr<PostSource> source = options_.make_source(cancel_);
    Progress progress = Progress::Idle;
    while (true) {
        {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, stop,
                           progress == Progress::Worked ? options_.pause : options_.check_interval,
                           [] { return false; });
        }
        if (stop.stop_requested()) return;
        progress = Progress::Idle;
        try {
            const support::UtcTime now = options_.clock();
            progress = work_once(analysis, options_.latest_outlook().get(), *source, now);
            prune_x_before(analysis, analysis::trend_day_of(now) - std::chrono::days(400));
        } catch (const std::exception& error) { // lapilli::sqlite::Error など
            options_.report(std::string("x sampling failed: ") + error.what());
        }
    }
}

XBoard::XBoard(std::filesystem::path data_dir, std::string problem)
    : data_dir_(std::move(data_dir)), problem_(std::move(problem)) {}

XState XBoard::read(support::UtcTime now) const {
    Database analysis = open_database(data_dir_);
    const TrendDay today = analysis::trend_day_of(now);
    const std::vector<RequestRecord> requests = requests_since(analysis, today);
    const MicroDollars spent = spent_in_month(analysis, now);
    XState state{.settings = load_x_settings(analysis),
                 .problem = problem_,
                 .spent = spent,
                 .is_over_cap = false,
                 .stopped_by = is_stopped_on(requests, today) ? requests.back().reason : "",
                 .usual_people = 0,
                 .topics = {}};
    constexpr MicroDollars kOnePage = 100 * (kPostPrice + kProfilePrice);
    state.is_over_cap = state.settings.is_enabled && !fits_cap(state.settings, spent, kOnePage);
    std::map<std::string, Tally> usual = tallies_between(analysis, today - kUsualMemory, today);
    state.usual_people = usual[""].authors.authors;
    if (const std::optional<TrendDay> day = analysis::last_day(analysis))
        state.topics = estimates_on(analysis, *day, usual[""]);
    return state;
}

void XBoard::save(const XSettings& settings) const {
    Database analysis = open_database(data_dir_);
    save_x_settings(analysis, settings);
}

} // namespace tendentia::x_sample
