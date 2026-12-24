// Domain: service-runtime
// tendentia-server: Tendentia の C++ 版。リポの直下を作業ディレクトリにして、Excubitor が起動する
//   tendentia-server                       サービスを動かす (設定は環境変数)
//   tendentia-server migrate --data <dir>  DB の表だけをそろえて終わる
#include "app/service.h"
#include "runtime/config.h"
#include "store/database.h"
#include "support/environment.h"
#include "support/path_text.h"

#include <portus/event_loop.hpp>
#include <portus/log.hpp>
#include <portus/stop_signal.hpp>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace tendentia;

constexpr int kDrainTimeoutMs = 5000;
constexpr int kUsageError = 2;

int migrate(std::string_view data_dir) {
    const lapilli::sqlite::Database database =
        store::open_database(support::path_from_utf8(data_dir));
    std::puts("[tendentia] schema is up to date");
    return database.is_open() ? 0 : 1;
}

int serve(const portus::Logger& log) {
    const auto config =
        runtime::read_runtime_config(support::read_environment, std::filesystem::current_path());
    if (!config) {
        log.error(config.error().message);
        return 1;
    }
    const lapilli::sqlite::Database database = store::open_database(config->data_dir);

    portus::EventLoop loop;
    portus::HttpServer http(loop, app::http_options({.version = TENDENTIA_APP_VERSION}, log));
    const portus::StopSignal stop(loop, [&](portus::StopReason reason) {
        log.info(std::string("stopping (") + portus::stop_reason_name(reason) + ")");
        http.drain(kDrainTimeoutMs, [&] { loop.stop(); });
    });
    const int port = http.listen(config->port, config->host);
    log.info(std::string(runtime::role_name(config->role)) + " listening on http://" +
             config->host + ":" + std::to_string(port) +
             " (data: " + support::utf8_from_path(config->data_dir) + ")");
    loop.run();
    http.close();
    return 0;
}

int run(std::span<const std::string_view> arguments, const portus::Logger& log) {
    if (arguments.empty()) return serve(log);
    if (arguments.size() == 3 && arguments[0] == "migrate" && arguments[1] == "--data")
        return migrate(arguments[2]);
    (void)std::fputs("usage: tendentia-server [migrate --data <dir>]\n", stderr);
    return kUsageError;
}

} // namespace

int main(int argc, char** argv) {
    portus::Logger log = portus::logger_from_env("tendentia");
    portus::install_terminate_handler(log);
    int code = 1;
    try {
        const std::vector<std::string_view> arguments(argv + (argc > 0 ? 1 : 0), argv + argc);
        code = run(arguments, log);
    } catch (const std::exception& error) {
        log.error(std::string("failed: ") + error.what());
    }
    log.flush();
    return code;
}
