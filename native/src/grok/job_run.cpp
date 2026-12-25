// Domain: trend-analysis
#include "grok/job_run.h"

#include "support/file_text.h"

#include <portus/crypto.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace tendentia::grok {
namespace {

using portus::Json;

constexpr const char* kStopped = "止められました";

enum class Next : std::uint8_t { Retry, GiveUp };

struct Attempt {
    std::optional<Json> answer;
    Next next = Next::GiveUp;
    std::string error;
};

Attempt failed(Next next, std::string error) {
    return {.answer = std::nullopt, .next = next, .error = std::move(error)};
}

Attempt read_answer(const std::filesystem::path& path) {
    constexpr std::uintmax_t kMaxBytes = std::uintmax_t{4} * 1024 * 1024;
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) ||
        std::filesystem::file_size(path, error) > kMaxBytes || error) {
        return failed(Next::Retry, "結果のファイルがありません");
    }
    const std::optional<std::string> text = support::read_file(path);
    if (!text) return failed(Next::Retry, "結果のファイルを読めません");
    try {
        Json answer = Json::parse(*text);
        if (answer.is_object())
            return {.answer = std::move(answer), .next = Next::GiveUp, .error = {}};
    } catch (const portus::JsonError&) { // 下で、形が違うとして扱う
        return failed(Next::Retry, "結果が JSON ではありません");
    }
    return failed(Next::Retry, "結果が JSON のオブジェクトではありません");
}

// 1 回分の委託を、終わりまで見る
class Watch {
public:
    Watch(GrokJobLauncher& launcher, const LaunchRequest& request,
          const RunEnvironment& environment, const RunLimits& limits)
        : launcher_(launcher),
          request_(request),
          environment_(environment),
          limits_(limits),
          asked_at_(environment.clock()) {}

    Attempt run() {
        while (true) {
            const support::Expected<RunStatus> status = launcher_.launch(request_);
            unreachable_ = status ? 0 : unreachable_ + 1;
            if (!status && unreachable_ >= limits_.unreachable_checks)
                return failed(Next::GiveUp, status.error().message);
            if (status) {
                if (std::optional<Attempt> end = end_of(*status)) return *std::move(end);
            }
            if (!environment_.wait(limits_.check_interval)) return failed(Next::GiveUp, kStopped);
        }
    }

private:
    std::optional<Attempt> end_of(const RunStatus& status) {
        switch (status.state) {
            case RunState::Completed: return read_answer(request_.save_path);
            case RunState::Failed:
                return failed(Next::Retry, "Grok の仕事が失敗しました: " + status.error);
            case RunState::Refused:
                return failed(Next::GiveUp, "Concordia が断りました: " + status.error);
            case RunState::Waiting:
            case RunState::Running: return end_by_time();
        }
        return std::nullopt;
    }

    std::optional<Attempt> end_by_time() {
        if (!started_at_) {
            const auto started = launcher_.started_at(request_.request_key);
            if (started) started_at_ = *started;
        }
        const support::UtcTime now = environment_.clock();
        if (started_at_ && now - *started_at_ > limits_.answer_within) {
            launcher_.close(request_.request_key);
            return failed(Next::Retry, "Grok の答えが時間内に来ませんでした");
        }
        if (!started_at_ && now - asked_at_ > limits_.queue_within) {
            launcher_.close(request_.request_key);
            return failed(Next::GiveUp, "Grok の順番が来ませんでした");
        }
        return std::nullopt;
    }

    GrokJobLauncher& launcher_;
    const LaunchRequest& request_;
    const RunEnvironment& environment_;
    const RunLimits& limits_;
    support::UtcTime asked_at_;
    std::optional<support::UtcTime> started_at_;
    int unreachable_ = 0;
};

} // namespace

support::Expected<Json> run_job(GrokJobLauncher& launcher, const JobRequest& request,
                                const RunEnvironment& environment, const RunLimits& limits) {
    std::error_code error;
    std::filesystem::create_directories(environment.work_dir, error);
    if (error) return support::failure("Grok の作業フォルダを作れません");
    std::string reason;
    for (int attempt = 1; attempt <= limits.attempts; ++attempt) {
        const std::string key = request_key(request, attempt);
        // 名前は印から決める。起動し直しても、前に頼んだ分の結果を受け取れる
        const std::filesystem::path save_path =
            environment.work_dir / (portus::hex(portus::sha256(key)) + ".json");
        const LaunchRequest launch{.job = request,
                                   .request_key = key,
                                   .work_dir = environment.work_dir,
                                   .save_path = save_path};
        Attempt result = Watch(launcher, launch, environment, limits).run();
        if (result.error == kStopped) return support::failure(kStopped);
        std::filesystem::remove(save_path, error); // 読んだあとは残さない
        if (result.answer) return *std::move(result.answer);
        reason = std::move(result.error);
        if (result.next == Next::GiveUp) break;
    }
    return support::failure(reason);
}

} // namespace tendentia::grok
