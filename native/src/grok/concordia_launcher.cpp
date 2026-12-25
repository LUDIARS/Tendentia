// Domain: trend-analysis
#include "grok/concordia_launcher.h"

#include "support/path_text.h"

#include <portus/net.hpp>
#include <portus/text.hpp>
#include <portus/util.hpp>
#include <portus/web/net/url.hpp>
#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <string_view>
#include <utility>

namespace tendentia::grok {
namespace {

using portus::Json;

constexpr int kOk = 200;
constexpr int kFirstClientError = 400;
constexpr int kFirstServerError = 500;

std::string trimmed(const std::optional<std::string>& text) {
    return text ? std::string(portus::ecma_trim(*text)) : std::string();
}

// 合言葉を平文で流すので、http はこの端末あてだけ
bool is_private_origin(const std::string& text) {
    constexpr std::array<std::string_view, 3> kLoopback{"localhost", "127.0.0.1", "[::1]"};
    const auto url = portus::web::net::parse_web_url(text);
    if (!url || url->origin() != text) return false;
    return url->protocol == "https:" ||
           (url->protocol == "http:" && std::ranges::contains(kLoopback, url->hostname));
}

bool is_token(std::string_view text) {
    constexpr std::size_t kMinLength = 32; // Concordia が受け付ける下限
    return text.size() >= kMinLength &&
           std::ranges::all_of(text, [](char c) { return c > ' ' && c <= '~'; });
}

// Concordia が決めた名前 ("grok_exit_1" など) だけを通す。ほかの文は画面に出さない
std::string error_name(const Json& written) {
    constexpr std::size_t kMaxLength = 80;
    const std::string& name = written.as_string();
    const bool is_name =
        !name.empty() && name.size() <= kMaxLength && std::ranges::all_of(name, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == ':';
        });
    return is_name ? name : "unknown";
}

RunState run_state(std::string_view status) {
    if (status == "completed") return RunState::Completed;
    if (status == "failed" || status == "spawn_failed") return RunState::Failed;
    if (status == "spawned" || status == "running") return RunState::Running;
    return RunState::Waiting; // queued, launching
}

} // namespace

support::Expected<ConcordiaAccess> read_concordia_access(
    const support::EnvironmentLookup& environment) {
    ConcordiaAccess access{.url = trimmed(environment("CONCORDIA_URL")),
                           .caller_token = trimmed(environment("CONCORDIA_TENDENTIA_TOKEN"))};
    if (access.url.ends_with('/')) access.url.pop_back();
    if (!is_private_origin(access.url)) {
        return support::failure(
            "Concordia の場所が渡されていないので、Grok の仕事を止めています (CONCORDIA_URL)");
    }
    if (!is_token(access.caller_token)) {
        return support::failure(
            "Concordia の合言葉が無いか形が違うので、Grok の仕事を止めています "
            "(CONCORDIA_TENDENTIA_TOKEN)");
    }
    return access;
}

ConcordiaLauncher::ConcordiaLauncher(ConcordiaAccess access,
                                     std::shared_ptr<const std::atomic<bool>> cancel)
    : access_(std::move(access)), cancel_(std::move(cancel)) {}

support::Expected<RunStatus> ConcordiaLauncher::launch(const LaunchRequest& request) {
    constexpr int kConflict = 409;
    Json args = Json::object({});
    for (const auto& [name, value] : request.job.inputs) args.set(name, value);
    args.set("save_path", support::utf8_from_path(request.save_path));
    // 決まった欄だけを送る。1 つでも多いと断られる
    const support::Expected<Answer> answer =
        send("/v1/delegation/invoke",
             Json::object({{"call_name", std::string(call_name(request.job.job))},
                           {"args", std::move(args)},
                           {"spawn", true},
                           {"cwd", support::utf8_from_path(request.work_dir)},
                           {"request_key", request.request_key},
                           {"triggered_by", "tendentia"}}));
    if (!answer) return support::Unexpected(answer.error());
    if (answer->status == kOk) {
        const Json& run = answer->body.at("run");
        const RunState state = run_state(run.at("status").as_string());
        return RunStatus{.state = state,
                         .error = state == RunState::Failed ? error_name(run.at("error")) : ""};
    }
    std::string error = error_name(answer->body.at("error"));
    if (answer->status == kConflict && error == "request_in_progress")
        return RunStatus{.state = RunState::Waiting, .error = {}};
    return RunStatus{.state = RunState::Refused, .error = std::move(error)};
}

support::Expected<std::optional<support::UtcTime>> ConcordiaLauncher::started_at(
    const std::string& request_key) {
    constexpr double kMaxSafeInteger = 9'007'199'254'740'991;
    const support::Expected<Answer> answer =
        send("/v1/knowledge-flow/runs/started?request_key=" +
                 portus::web::url::encode_uri_component(request_key),
             Json());
    if (!answer) return support::Unexpected(answer.error());
    if (answer->status != kOk)
        return support::failure("開始の時刻を断られました: " +
                                error_name(answer->body.at("error")));
    const Json& started = answer->body.at("started_at");
    if (!started.is_number() || started.as_number() < 0 || started.as_number() > kMaxSafeInteger)
        return std::optional<support::UtcTime>();
    return std::optional(support::UtcTime(
        std::chrono::milliseconds(static_cast<std::int64_t>(started.as_number()))));
}

void ConcordiaLauncher::close(const std::string& request_key) {
    // 届かなくても、Concordia が自分の時間の上限で閉じる
    (void)send("/v1/knowledge-flow/runs/complete",
               Json::object({{"request_key", request_key}, {"outcome", "failed"}}));
}

support::Expected<ConcordiaLauncher::Answer> ConcordiaLauncher::send(const std::string& target,
                                                                     const Json& body) const {
    constexpr int kTimeoutMs = 30'000;
    portus::FetchRequest request;
    request.headers = {{"x-concordia-tendentia-caller", access_.caller_token}};
    request.timeout_ms = kTimeoutMs;
    request.cancel = cancel_;
    if (!body.is_null()) {
        request.method = "POST";
        request.headers.emplace_back("content-type", "application/json");
        request.body = body.dump();
    }
    try {
        const portus::FetchResponse response = portus::fetch(access_.url + target, request);
        if (response.status >= kFirstServerError || response.status < kOk)
            return support::failure("Concordia が HTTP " + std::to_string(response.status) +
                                    " を返しました");
        if (response.status > kOk && response.status < kFirstClientError)
            return support::failure("Concordia の応答が決まった形ではありません");
        return Answer{.status = response.status, .body = Json::parse(response.body)};
    } catch (const portus::FetchError&) { // 理由に宛先が入るので、そのままは出さない
        return support::failure("Concordia に届きません");
    } catch (const portus::JsonError&) {
        return support::failure("Concordia の応答が JSON ではありません");
    }
}

} // namespace tendentia::grok
