// Domain: trend-analysis
// 偽の Concordia だけを相手にする。Grok は動かさない
#include "grok/concordia_launcher.h"
#include "grok/grok_job.h"
#include "grok/job_run.h"
#include "support/path_text.h"
#include "testing.h"

#include <portus/event_loop.hpp>
#include <portus/http.hpp>
#include <portus/json.hpp>
#include <portus/text.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace tendentia;
using namespace tendentia::grok;
using namespace std::chrono_literals;
using portus::Json;
using support::Expected;

const std::string kToken = "fake-caller-token-for-tests-only-0123";

JobRequest context_job() {
    return {.job = Job::Context,
            .subject = "42",
            .date = "2026-12-25",
            .inputs = {{"topic", "見本の話題"},
                       {"from", "2026-12-24T00:00:00+09:00"},
                       {"to", "2026-12-25T00:00:00+09:00"}}};
}

// 決めておいた答えを順に返す。最後の答えは繰り返す
class ScriptedLauncher final : public GrokJobLauncher {
public:
    struct Step {
        std::optional<RunStatus> status; // 無ければ、届かなかった
        std::string file;                // 空でなければ、答える前に保存先へ書く
    };
    explicit ScriptedLauncher(std::deque<Step> steps) : steps_(std::move(steps)) {}

    Expected<RunStatus> launch(const LaunchRequest& request) override {
        keys.push_back(request.request_key);
        const Step step = steps_.front();
        if (steps_.size() > 1) steps_.pop_front();
        if (!step.file.empty()) std::ofstream(request.save_path, std::ios::binary) << step.file;
        if (!step.status) return support::failure("Concordia に届きません");
        return *step.status;
    }
    Expected<std::optional<support::UtcTime>> started_at(const std::string&) override {
        return started;
    }
    void close(const std::string& request_key) override { closed.push_back(request_key); }

    std::vector<std::string> keys;
    std::vector<std::string> closed;
    std::optional<support::UtcTime> started;

private:
    std::deque<Step> steps_;
};

ScriptedLauncher::Step answers(RunState state, std::string file = {}, std::string error = {}) {
    return {.status = RunStatus{.state = state, .error = std::move(error)},
            .file = std::move(file)};
}

// 待つたびに時計が進む。待った回数が limit に届いたら止める
struct Runner {
    testing::TempFolder folder;
    support::UtcTime now{};
    int waits = 0;
    int stop_after = 100'000;

    std::string run(GrokJobLauncher& launcher) {
        const RunEnvironment environment{.work_dir = folder.path() / "grok",
                                         .wait =
                                             [this](std::chrono::milliseconds time) {
                                                 now += time;
                                                 return ++waits < stop_after;
                                             },
                                         .clock = [this] { return now; }};
        const Expected<Json> answer = run_job(launcher, context_job(), environment);
        return answer ? answer->dump() : answer.error().message;
    }
    [[nodiscard]] bool is_empty() const {
        return std::filesystem::is_empty(folder.path() / "grok");
    }
};

const std::string kFirstKey = "tendentia:T-6:42:2026-12-25:f9861e1c9581:1";
const std::string kSecondKey = "tendentia:T-6:42:2026-12-25:f9861e1c9581:2";

// 案に書かれた受付の決まりを、そのまま確かめる
class FakeConcordia {
public:
    struct Reply {
        int status;
        std::string body;
    };

    FakeConcordia() {
        portus::HttpServerOptions options;
        const auto handle = [this](portus::RequestContext& request) { return answer(request); };
        options.routes.emplace_back("GET", "/{rest:*}", handle);
        options.routes.emplace_back("POST", "/{rest:*}", handle).without_body_merge();
        http_.emplace(loop_.loop(), std::move(options));
        loop_.loop().dispatch_sync([&] { port_ = http_->listen(0); });
    }
    ~FakeConcordia() { http_->close(); }
    FakeConcordia(const FakeConcordia&) = delete;
    FakeConcordia& operator=(const FakeConcordia&) = delete;

    [[nodiscard]] ConcordiaAccess access(const std::string& token = kToken) const {
        return {.url = "http://127.0.0.1:" + std::to_string(port_), .caller_token = token};
    }
    void reply_with(int status, std::string body) {
        const std::scoped_lock lock(mutex_);
        reply_ = Reply{.status = status, .body = std::move(body)};
    }
    // 決めた答えを順に返す。使い切ったら、reply_with の答えに戻る
    void play(std::deque<Reply> replies) {
        const std::scoped_lock lock(mutex_);
        replies_ = std::move(replies);
        keys_.clear();
    }
    // 委託の口に届いた request_key
    [[nodiscard]] std::vector<std::string> keys() const {
        const std::scoped_lock lock(mutex_);
        return keys_;
    }
    [[nodiscard]] std::string last_target() const {
        const std::scoped_lock lock(mutex_);
        return target_;
    }
    [[nodiscard]] std::string last_body() const {
        const std::scoped_lock lock(mutex_);
        return body_;
    }

private:
    portus::Reply answer(const portus::RequestContext& request) {
        const std::scoped_lock lock(mutex_);
        target_ = request.target;
        body_ = request.body;
        if (request.headers.get("x-concordia-tendentia-caller") != kToken)
            return {403, R"({"error":"tendentia_caller_rejected"})"};
        if (target_ == "/v1/delegation/invoke") {
            keys_.push_back(Json::parse(body_).at("request_key").as_string());
            if (!replies_.empty()) {
                const Reply reply = std::move(replies_.front());
                replies_.pop_front();
                return {reply.status, reply.body};
            }
        }
        return {reply_.status, reply_.body};
    }

    mutable std::mutex mutex_;
    std::deque<Reply> replies_;
    std::vector<std::string> keys_;
    Reply reply_{.status = 200, .body = "{}"};
    std::string target_;
    std::string body_;
    portus::LoopThread loop_;
    std::optional<portus::HttpServer> http_;
    int port_ = 0;
};

std::string text_of(const Expected<RunStatus>& status) {
    if (!status) return status.error().message;
    const std::vector<std::string> names{"waiting", "running", "completed", "failed", "refused"};
    const std::string& name = names.at(static_cast<std::size_t>(status->state));
    return status->error.empty() ? name : name + " " + status->error;
}

} // namespace

TENDENTIA_TEST("印: 仕事と日付と入力と何回目かで決まり、長い言葉や記号は要約して上限に収める") {
    TENDENTIA_CHECK_TEXT(request_key(context_job(), 1), kFirstKey);
    JobRequest later = context_job(); // 入力が違えば、別の委託になる
    later.inputs.back().second = "2026-12-25T06:00:00+09:00";
    TENDENTIA_CHECK(request_key(later, 1) != kFirstKey);
    JobRequest daily{.job = Job::Daily, .subject = {}, .date = "2026-12-25", .inputs = {}};
    TENDENTIA_CHECK_TEXT(request_key(daily, 2), "tendentia:T-1:2026-12-25:2");
    daily.subject = "話題\n" + std::string(500, 'x');
    const std::string key = request_key(daily, 1);
    TENDENTIA_CHECK(key.size() <= 200 && key.starts_with("tendentia:T-1:"));
    TENDENTIA_CHECK(std::ranges::all_of(key, [](char c) { return c > ' ' && c <= '~'; }));
    TENDENTIA_CHECK_TEXT(std::string(call_name(Job::MissReview)), "grok-trend-miss-review");
}

TENDENTIA_TEST("入力の文字列: 改行と制御文字を空白にし、2,000 文字で切る") {
    TENDENTIA_CHECK_TEXT(input_text("猫\n# 見出し\t\x7F\xE2\x80\xA8"
                                    "終"),
                         "猫 # 見出し   終");
    TENDENTIA_CHECK(portus::utf16_length(input_text(std::string(3000, 'a'))) == 2000);
    const std::string cut = input_text(std::string(1999, 'a') + "🎮");
    TENDENTIA_CHECK(cut.size() == 1999); // 絵文字を半分にしない
}

TENDENTIA_TEST("合言葉か場所が足りなければ、理由を返す。値は出さない") {
    const auto read = [](std::string url, std::string token) {
        return read_concordia_access([url, token](const std::string& name) {
            const std::string& value = name == "CONCORDIA_URL" ? url : token;
            return value.empty() ? std::nullopt : std::optional(value);
        });
    };
    const std::string url = "http://127.0.0.1:11111";
    TENDENTIA_CHECK(read(url + "/", " " + kToken + " ")->caller_token == kToken);
    TENDENTIA_CHECK(!read({}, kToken));
    TENDENTIA_CHECK(!read("http://192.0.2.1:11111", kToken)); // 平文でほかの端末へ送らない
    for (const std::string& wrong : {std::string(), std::string("too-short"), kToken + "\nx: y"}) {
        const auto refused = read(url, wrong);
        TENDENTIA_CHECK(!refused);
        TENDENTIA_CHECK(wrong.empty() || !refused.error().message.contains(wrong));
        TENDENTIA_CHECK(refused.error().message.contains("Grok の仕事を止めています"));
    }
}

TENDENTIA_TEST("頼み方: 決まった欄だけを、合言葉を付けて送る") {
    FakeConcordia concordia;
    ConcordiaLauncher launcher(concordia.access(), nullptr);
    const testing::TempFolder folder;
    const JobRequest job = context_job();
    const LaunchRequest request{.job = job,
                                .request_key = kFirstKey,
                                .work_dir = folder.path(),
                                .save_path = folder.path() / "out.json"};
    concordia.reply_with(200, R"({"ok":true,"run":{"status":"queued","error":null}})");
    TENDENTIA_CHECK_TEXT(text_of(launcher.launch(request)), "waiting");
    TENDENTIA_CHECK_TEXT(concordia.last_target(), "/v1/delegation/invoke");
    const Json expected = Json::object(
        {{"call_name", "grok-trend-context"},
         {"args", Json::object({{"topic", "見本の話題"},
                                {"from", "2026-12-24T00:00:00+09:00"},
                                {"to", "2026-12-25T00:00:00+09:00"},
                                {"save_path", support::utf8_from_path(request.save_path)}})},
         {"spawn", true},
         {"cwd", support::utf8_from_path(folder.path())},
         {"request_key", kFirstKey},
         {"triggered_by", "tendentia"}});
    TENDENTIA_CHECK_TEXT(concordia.last_body(), expected.dump());

    const auto answer = [&](int status, const char* body) {
        concordia.reply_with(status, body);
        return text_of(launcher.launch(request));
    };
    TENDENTIA_CHECK_TEXT(answer(200, R"({"run":{"status":"launching"}})"), "waiting");
    TENDENTIA_CHECK_TEXT(answer(200, R"({"run":{"status":"running"}})"), "running");
    TENDENTIA_CHECK_TEXT(answer(200, R"({"run":{"status":"completed"}})"), "completed");
    TENDENTIA_CHECK_TEXT(answer(200, R"({"run":{"status":"failed","error":"grok_exit_1"}})"),
                         "failed grok_exit_1");
    TENDENTIA_CHECK_TEXT(answer(200, R"({"run":{"status":"spawn_failed","error":"C:\\x y"}})"),
                         "failed unknown"); // 決まった名前でない文は出さない
    TENDENTIA_CHECK_TEXT(answer(409, R"({"error":"request_in_progress"})"), "waiting");
    TENDENTIA_CHECK_TEXT(answer(409, R"({"error":"request_key_in_use"})"),
                         "refused request_key_in_use");
    TENDENTIA_CHECK_TEXT(answer(400, R"({"error":"tendentia_template_modified"})"),
                         "refused tendentia_template_modified");
    TENDENTIA_CHECK_TEXT(answer(503, "{}"), "Concordia が HTTP 503 を返しました");
    TENDENTIA_CHECK_TEXT(answer(200, "<html>"), "Concordia の応答が JSON ではありません");

    ConcordiaLauncher stranger(concordia.access("another-token-another-token-another"), nullptr);
    TENDENTIA_CHECK_TEXT(text_of(stranger.launch(request)), "refused tendentia_caller_rejected");
}

TENDENTIA_TEST("開始の時刻と、閉じる口も、合言葉を付けて送る") {
    FakeConcordia concordia;
    ConcordiaLauncher launcher(concordia.access(), nullptr);
    concordia.reply_with(200, R"({"started_at":null})");
    TENDENTIA_CHECK(!launcher.started_at(kFirstKey).value());
    TENDENTIA_CHECK_TEXT(concordia.last_target(),
                         "/v1/knowledge-flow/runs/started?request_key="
                         "tendentia%3AT-6%3A42%3A2026-12-25%3Af9861e1c9581%3A1");
    concordia.reply_with(200, R"({"started_at":1766620800000})");
    TENDENTIA_CHECK(launcher.started_at(kFirstKey).value() ==
                    support::UtcTime(std::chrono::milliseconds(1'766'620'800'000)));
    concordia.reply_with(403, R"({"error":"tendentia_caller_required"})");
    TENDENTIA_CHECK(!launcher.started_at(kFirstKey));
    launcher.close(kFirstKey);
    TENDENTIA_CHECK_TEXT(concordia.last_target(), "/v1/knowledge-flow/runs/complete");
    TENDENTIA_CHECK_TEXT(concordia.last_body(),
                         R"({"request_key":")" + kFirstKey + R"(","outcome":"failed"})");
    ConcordiaLauncher away({.url = "http://127.0.0.1:1", .caller_token = kToken}, nullptr);
    TENDENTIA_CHECK_TEXT(away.started_at(kFirstKey).error().message, "Concordia に届きません");
}

TENDENTIA_TEST("待って受け取る: 順番待ちも時間切れに数えず、読んだファイルは消す") {
    Runner runner;
    std::deque<ScriptedLauncher::Step> steps(200, answers(RunState::Waiting)); // 33 分の順番待ち
    steps.push_back(answers(RunState::Completed, R"({"findings":[]})"));
    ScriptedLauncher launcher(std::move(steps));
    TENDENTIA_CHECK_TEXT(runner.run(launcher), R"({"findings":[]})");
    TENDENTIA_CHECK(runner.is_empty() && launcher.closed.empty());
    TENDENTIA_CHECK(launcher.keys.back() == kFirstKey);
}

TENDENTIA_TEST("失敗は 15 分を待たずに分かり、番号を変えて 1 回だけやり直す") {
    Runner runner;
    ScriptedLauncher recovers({answers(RunState::Running),
                               answers(RunState::Failed, {}, "grok_exit_1"),
                               answers(RunState::Completed, R"({"ok":1})")});
    TENDENTIA_CHECK_TEXT(runner.run(recovers), R"({"ok":1})");
    TENDENTIA_CHECK(recovers.keys == std::vector<std::string>({kFirstKey, kFirstKey, kSecondKey}));

    ScriptedLauncher fails({answers(RunState::Failed, {}, "grok_time_limit")});
    TENDENTIA_CHECK_TEXT(runner.run(fails), "Grok の仕事が失敗しました: grok_time_limit");
    TENDENTIA_CHECK(fails.keys == std::vector<std::string>({kFirstKey, kSecondKey}));

    for (const char* broken : {"[1]", "{", ""}) {
        ScriptedLauncher launcher({answers(RunState::Completed, broken)});
        TENDENTIA_CHECK(runner.run(launcher).starts_with("結果"));
        TENDENTIA_CHECK(launcher.keys.size() == 2 && runner.is_empty());
    }
}

TENDENTIA_TEST("送り直し: 起動の途中は同じ印で待ち、起こせなかった委託は番号を変えて頼み直す") {
    FakeConcordia concordia;
    ConcordiaLauncher launcher(concordia.access(), nullptr);
    concordia.reply_with(200, R"({"started_at":null})");
    concordia.play(
        {{409, R"({"error":"request_in_progress"})"},
         {200, R"({"reused":true,"terminal":false,"run":{"status":"launching","error":null}})"},
         {200, R"({"reused":true,"terminal":true,"run":{"status":"spawn_failed",)"
               R"("error":"grok_not_found"}})"},
         {409, R"({"error":"request_in_progress"})"},
         {200, R"({"reused":true,"terminal":true,"run":{"status":"spawn_failed",)"
               R"("error":"grok_not_found"}})"}});
    Runner runner;
    TENDENTIA_CHECK_TEXT(runner.run(launcher), "Grok の仕事が失敗しました: grok_not_found");
    TENDENTIA_CHECK(concordia.keys() == std::vector<std::string>({kFirstKey, kFirstKey, kFirstKey,
                                                                  kSecondKey, kSecondKey}));
}

TENDENTIA_TEST("動き始めて 15 分で答えが無ければ、閉じてからやり直す。断られたらやり直さない") {
    Runner runner;
    ScriptedLauncher slow({answers(RunState::Running)});
    slow.started = runner.now;
    TENDENTIA_CHECK_TEXT(runner.run(slow), "Grok の答えが時間内に来ませんでした");
    TENDENTIA_CHECK(slow.closed == std::vector<std::string>({kFirstKey, kSecondKey}));

    ScriptedLauncher queued({answers(RunState::Waiting)});
    TENDENTIA_CHECK_TEXT(runner.run(queued), "Grok の順番が来ませんでした");
    TENDENTIA_CHECK(queued.closed == std::vector<std::string>{kFirstKey});

    ScriptedLauncher refused({answers(RunState::Refused, {}, "tendentia_template_modified")});
    TENDENTIA_CHECK_TEXT(runner.run(refused),
                         "Concordia が断りました: tendentia_template_modified");
    TENDENTIA_CHECK(refused.keys.size() == 1);
}

TENDENTIA_TEST("届かないときは少し待って続け、止められたら委託を残して戻る") {
    Runner runner;
    const ScriptedLauncher::Step lost{.status = std::nullopt, .file = {}};
    ScriptedLauncher blinks({lost, lost, answers(RunState::Completed, "{}")});
    TENDENTIA_CHECK_TEXT(runner.run(blinks), "{}");
    ScriptedLauncher away({lost});
    TENDENTIA_CHECK_TEXT(runner.run(away), "Concordia に届きません");
    TENDENTIA_CHECK(away.keys.size() == 6);

    runner.waits = 0;
    runner.stop_after = 2;
    ScriptedLauncher running({answers(RunState::Running)});
    TENDENTIA_CHECK_TEXT(runner.run(running), "止められました");
    TENDENTIA_CHECK(running.closed.empty());
    // 起動し直したあと、同じ印で続きを受け取る
    runner.stop_after = 100'000;
    ScriptedLauncher done({answers(RunState::Completed, R"({"later":true})")});
    TENDENTIA_CHECK_TEXT(runner.run(done), R"({"later":true})");
    TENDENTIA_CHECK(done.keys.front() == running.keys.front());
}
