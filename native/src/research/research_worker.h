// Domain: trend-analysis
#pragma once
// Grok と Claude に頼む仕事を、1 つずつ進めるスレッド。答えを数分待つので、予測とは別に動かす
#include "analysis/outlook.h"
#include "grok/job_launcher.h"
#include "research/context_note.h"
#include "research/page_proof.h"
#include "research/research_store.h"
#include "support/expected.h"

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
#include <vector>

namespace tendentia::research {

using CancelFlag = std::shared_ptr<const std::atomic<bool>>;

struct WorkerOptions {
    std::filesystem::path data_dir;
    std::function<std::shared_ptr<const analysis::Outlook>()> latest_outlook;
    std::function<void()> on_change; // 証拠か文が増えたとき。見通しを読み直してもらう
    std::function<void(const std::string& message)> report;
    // 頼む相手。Grok のほうは、設定が足りなければ空を返す
    std::function<std::unique_ptr<grok::GrokJobLauncher>(CancelFlag cancel)> make_grok;
    std::function<std::unique_ptr<ContextWriter>(CancelFlag cancel)> make_writer;
    std::function<PageReader(CancelFlag cancel)> make_page_reader;
    std::chrono::milliseconds check_interval{60'000};
    std::function<support::UtcTime()> clock = support::current_time;
};

// Thread-safety: thread-safe
class ResearchWorker {
public:
    explicit ResearchWorker(WorkerOptions options); // DB を開けなければ例外
    ~ResearchWorker(); // 待っている委託は閉じない。次に起動したとき、続きを受け取る
    ResearchWorker(const ResearchWorker&) = delete;
    ResearchWorker& operator=(const ResearchWorker&) = delete;

private:
    void run(lapilli::sqlite::Database& analysis, const std::stop_token& stop);
    [[nodiscard]] bool wait(const std::stop_token& stop, std::chrono::milliseconds time);

    WorkerOptions options_;
    std::shared_ptr<std::atomic<bool>> cancel_ = std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::jthread thread_; // 最後に置く。ほかのメンバを使うので、先に止まる
};

// 画面のための読み書き。呼ぶたびに接続を開くので、どのスレッドからでも使える
struct ResearchState {
    ResearchSettings settings;
    std::string grok_problem;     // Grok に頼めない理由。頼めるなら空
    bool is_grok_stopped = false; // 続けて失敗したので、今日はもう頼まない
    bool is_writer_stopped = false;
    std::vector<RunRecord> recent;                              // 新しい順に 10 件
    std::map<std::string, std::vector<ContextNote>> notes;      // 最新の日の、話題ごとの文
    std::map<std::string, std::vector<std::string>> population; // 話題ごとの、母数の手がかり
};
class ResearchBoard {
public:
    ResearchBoard(std::filesystem::path data_dir, std::string grok_problem);
    [[nodiscard]] ResearchState read(support::UtcTime now) const;
    void save(const ResearchSettings& settings) const;

private:
    std::filesystem::path data_dir_;
    std::string grok_problem_;
};

} // namespace tendentia::research
