// Domain: service-runtime
// tendentia-server: Tendentia の C++ 版。リポの直下を作業ディレクトリにして、Excubitor が起動する
//   tendentia-server                       サービスを動かす (設定は環境変数)
//   tendentia-server migrate --data <dir>  DB の表だけをそろえて終わる
#include "access/cf_access.h"
#include "access/entrance.h"
#include "access/gate.h"
#include "app/service.h"
#include "app/sync_export_route.h"
#include "app/trend_api.h"
#include "crawl/crawl_worker.h"
#include "replica/puller.h"
#include "runtime/config.h"
#include "store/connection_pool.h"
#include "store/database.h"
#include "support/environment.h"
#include "support/path_text.h"
#include "trend_source/fetch_source.h"

#include <portus/event_loop.hpp>
#include <portus/log.hpp>
#include <portus/stop_signal.hpp>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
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

support::Expected<access::Gate> make_gate(bool is_read_only, const portus::Logger& log) {
    support::Expected<access::PublicEntrance> entrance =
        access::read_public_entrance(support::read_environment);
    if (!entrance) return support::Unexpected(entrance.error());
    support::Expected<std::optional<access::CfAccessConfig>> cf_access =
        access::read_cf_access_config(support::read_environment);
    if (!cf_access) return support::Unexpected(cf_access.error());
    log.info("public entrance: " + entrance->origin.value_or("none") +
             " / Cloudflare Access: " + (*cf_access ? "configured" : "not configured (read only)"));
    access::GateOptions options;
    options.entrance = std::move(entrance).value();
    if (*cf_access) options.verifier = std::make_shared<access::CfAccessVerifier>(**cf_access);
    options.is_read_only = is_read_only;
    return access::Gate(std::move(options));
}

// 定期の巡回と、画面から頼まれた巡回
crawl::WorkerOptions crawler_options(const std::filesystem::path& data_dir,
                                     const portus::Logger& log) {
    crawl::WorkerOptions options;
    options.data_dir = data_dir;
    options.make_fetcher = [](std::shared_ptr<const std::atomic<bool>> cancel) {
        return [pages = trend_source::public_pages(std::move(cancel))](
                   const trend::Source& source, std::size_t limit, support::UtcTime now) {
            return trend_source::fetch_source(source, limit, now, pages);
        };
    };
    options.report = [log](const std::string& message) { log.warn(message); };
    return options;
}

// 本社 (collector) からの写し
replica::PullerOptions puller_options(const runtime::RuntimeConfig& config,
                                      const portus::Logger& log) {
    replica::PullerOptions options;
    options.data_dir = config.data_dir;
    options.upstream_url = config.upstream_url.value_or("");
    options.report = [log](const support::Expected<replica::PullResult>& result) {
        if (!result) {
            log.warn("replication failed: " + result.error().message);
        } else if (result->applied.snapshots > 0) {
            log.info("replicated " + std::to_string(result->applied.snapshots) + " snapshots / " +
                     std::to_string(result->applied.items) + " items");
        }
    };
    return options;
}

int serve(const portus::Logger& log) {
    const auto config =
        runtime::read_runtime_config(support::read_environment, std::filesystem::current_path());
    if (!config) {
        log.error(config.error().message);
        return 1;
    }
    const bool is_viewer = config->role == runtime::Role::Viewer;
    const support::Expected<access::Gate> gate = make_gate(is_viewer, log);
    if (!gate) {
        log.error(gate.error().message);
        return 1;
    }
    store::ConnectionPool database(config->data_dir);
    (void)database.borrow(); // 表をそろえる。開けなければ、ここで止まる
    std::optional<crawl::CrawlWorker> crawler;
    std::optional<replica::ReplicaPuller> puller;
    if (is_viewer) {
        puller.emplace(puller_options(*config, log));
    } else {
        crawler.emplace(crawler_options(config->data_dir, log));
    }
    app::TrendApi trend({.database = database,
                         .gate = *gate,
                         .crawler = crawler ? &*crawler : nullptr,
                         .run_personal = {}});
    std::vector<portus::RouteDef> api_routes = trend.routes();
    if (!is_viewer) api_routes.push_back(app::sync_export_route(database, *gate));

    portus::EventLoop loop;
    portus::HttpServer http(loop, app::http_options({.version = TENDENTIA_APP_VERSION,
                                                     .web_dir = config->web_dir,
                                                     .gate = *gate,
                                                     .api_routes = std::move(api_routes)},
                                                    log));
    const portus::StopSignal stop(loop, [&](portus::StopReason reason) {
        log.info(std::string("stopping (") + portus::stop_reason_name(reason) + ")");
        if (crawler) crawler->stop(); // 巡回を待つ応答が残っていると、閉じるのを待たされる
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
