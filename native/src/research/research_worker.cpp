// Domain: trend-analysis
#include "research/research_worker.h"

#include "analysis/analysis_store.h"
#include "research/desk.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <optional>
#include <utility>

namespace tendentia::research {
namespace {

lapilli::sqlite::Database open_database(const std::filesystem::path& data_dir) {
    lapilli::sqlite::Database analysis = analysis::open_analysis_database(data_dir);
    ensure_research_tables(analysis);
    return analysis;
}

} // namespace

ResearchWorker::ResearchWorker(WorkerOptions options)
    : options_(std::move(options)),
      thread_([this, analysis = open_database(options_.data_dir)](
                  const std::stop_token& stop) mutable { run(analysis, stop); }) {}

ResearchWorker::~ResearchWorker() {
    cancel_->store(true);
    thread_.request_stop();
}

bool ResearchWorker::wait(const std::stop_token& stop, std::chrono::milliseconds time) {
    std::unique_lock lock(mutex_);
    wake_.wait_for(lock, stop, time, [] { return false; });
    return !stop.stop_requested();
}

void ResearchWorker::run(lapilli::sqlite::Database& analysis, const std::stop_token& stop) {
    const std::unique_ptr<grok::GrokJobLauncher> grok = options_.make_grok(cancel_);
    const std::unique_ptr<ContextWriter> writer = options_.make_writer(cancel_);
    const DeskTools tools{
        .grok = grok.get(),
        .writer = writer.get(),
        .read_page = options_.make_page_reader(cancel_),
        .environment = {.work_dir = options_.data_dir / "grok-jobs",
                        .wait = [&](std::chrono::milliseconds time) { return wait(stop, time); },
                        .clock = options_.clock}};
    Progress progress = Progress::Idle;
    while (progress != Progress::Stopped) {
        const bool can_go_on = progress == Progress::Worked || wait(stop, options_.check_interval);
        if (!can_go_on || stop.stop_requested()) return;
        progress = Progress::Idle;
        try {
            const std::shared_ptr<const analysis::Outlook> outlook = options_.latest_outlook();
            progress = work_once(analysis, outlook.get(), tools);
            if (progress == Progress::Worked) options_.on_change();
        } catch (const std::exception& error) { // lapilli::sqlite::Error など
            options_.report(std::string("research failed: ") + error.what());
        }
    }
}

ResearchBoard::ResearchBoard(std::filesystem::path data_dir, std::string grok_problem)
    : data_dir_(std::move(data_dir)), grok_problem_(std::move(grok_problem)) {}

ResearchState ResearchBoard::read(support::UtcTime now) const {
    constexpr std::size_t kRecent = 10;
    lapilli::sqlite::Database analysis = open_database(data_dir_);
    const analysis::TrendDay today = japan_date(now);
    std::vector<RunRecord> runs = runs_since(analysis, today - std::chrono::days(kRecent));
    ResearchState state{.settings = load_settings(analysis),
                        .grok_problem = grok_problem_,
                        .is_grok_stopped = is_stopped_today(runs, false, today),
                        .is_writer_stopped = is_stopped_today(runs, true, today),
                        .recent = {},
                        .notes = {},
                        .population = population_sources(analysis, today - std::chrono::days(3))};
    if (const std::optional<analysis::TrendDay> day = analysis::last_day(analysis))
        state.notes = notes_on(analysis, *day);
    std::ranges::reverse(runs);
    if (runs.size() > kRecent) runs.resize(kRecent);
    state.recent = std::move(runs);
    return state;
}

void ResearchBoard::save(const ResearchSettings& settings) const {
    lapilli::sqlite::Database analysis = open_database(data_dir_);
    save_settings(analysis, settings);
}

} // namespace tendentia::research
