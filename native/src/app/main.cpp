// Domain: service-runtime
// tendentia-server: Tendentia の C++ 版。リポの直下を作業ディレクトリにして、Excubitor が起動する
//   tendentia-server                       サービスを動かす (設定は環境変数)
//   tendentia-server migrate --data <dir>  DB の表だけをそろえて終わる
//   tendentia-server data-export …         データの書き出し、取り込み、Memoria からの移行。引数は
//                                          transfer/commands.h
#include "access/cf_access.h"
#include "access/entrance.h"
#include "access/gate.h"
#include "analysis/analysis_worker.h"
#include "app/screen_api.h"
#include "app/service.h"
#include "app/session_api.h"
#include "app/sync_export_route.h"
#include "app/trend_api.h"
#include "crawl/crawl_worker.h"
#include "grok/concordia_launcher.h"
#include "login/login_config.h"
#include "login/login_service.h"
#include "morning/commands.h"
#include "replica/puller.h"
#include "research/claude_writer.h"
#include "research/research_worker.h"
#include "runtime/config.h"
#include "store/connection_pool.h"
#include "store/database.h"
#include "support/environment.h"
#include "support/path_text.h"
#include "transfer/commands.h"
#include "trend_source/fetch_source.h"
#include "x_sample/x_client.h"
#include "x_sample/x_worker.h"

#include <portus/event_loop.hpp>
#include <portus/log.hpp>
#include <portus/stop_signal.hpp>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iterator>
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

int show_result(std::string_view command, const support::Expected<std::string>& done) {
    if (!done) {
        const std::string message =
            "tendentia " + std::string(command) + " failed: " + done.error().message + "\n";
        (void)std::fputs(message.c_str(), stderr);
        return 1;
    }
    (void)std::fputs(done->c_str(), stdout);
    return 0;
}

int transfer_data(std::string_view command, std::span<const std::string_view> arguments) {
    return show_result(command, transfer::run_transfer_command(
                                    command, arguments,
                                    runtime::read_data_dir(support::read_environment,
                                                           std::filesystem::current_path())));
}

support::Expected<access::Gate> make_gate(access::PublicEntrance entrance, bool is_read_only,
                                          login::LoginService* login, const portus::Logger& log) {
    support::Expected<std::optional<access::CfAccessConfig>> cf_access =
        access::read_cf_access_config(support::read_environment);
    if (!cf_access) return support::Unexpected(cf_access.error());
    log.info("public entrance: " + entrance.origin.value_or("none") +
             " / Cloudflare Access: " + (*cf_access ? "configured" : "not configured (read only)"));
    access::GateOptions options;
    options.entrance = std::move(entrance);
    if (*cf_access) options.verifier = std::make_shared<access::CfAccessVerifier>(**cf_access);
    options.is_read_only = is_read_only;
    if (login != nullptr) {
        options.find_user = [login](const std::string& session) {
            return login->sessions.check(session);
        };
    }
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

// Grok と Claude に頼む仕事。画面で入れるまでは、どちらも起きない
research::WorkerOptions research_options(const std::filesystem::path& data_dir,
                                         analysis::AnalysisWorker& analyst,
                                         std::optional<grok::ConcordiaAccess> concordia,
                                         const portus::Logger& log) {
    research::WorkerOptions options;
    options.data_dir = data_dir;
    options.latest_outlook = [&analyst] { return analyst.latest(); };
    options.on_change = [&analyst] { analyst.refresh(); };
    options.report = [log](const std::string& message) { log.warn(message); };
    options.make_grok =
        [concordia = std::move(concordia)](
            const research::CancelFlag& cancel) -> std::unique_ptr<grok::GrokJobLauncher> {
        return concordia ? std::make_unique<grok::ConcordiaLauncher>(*concordia, cancel) : nullptr;
    };
    options.make_writer = [data_dir](const research::CancelFlag& cancel) {
        return std::make_unique<research::ClaudeWriter>(
            research::ClaudeOptions{.work_dir = data_dir / "claude-empty"}, cancel);
    };
    options.make_page_reader = [](const research::CancelFlag& cancel) -> research::PageReader {
        return [pages = trend_source::public_pages(cancel)](const std::string& url) {
            return pages.get(url, "text/html, application/xhtml+xml, */*;q=0.5");
        };
    };
    return options;
}

// X から取るもの。画面で上限額と一緒に入れるまでは、つながない
x_sample::XWorkerOptions x_options(const std::filesystem::path& data_dir,
                                   analysis::AnalysisWorker& analyst, std::string key,
                                   const portus::Logger& log) {
    x_sample::XWorkerOptions options;
    options.data_dir = data_dir;
    options.latest_outlook = [&analyst] { return analyst.latest(); };
    options.make_source = [key = std::move(key)](const x_sample::CancelFlag& cancel) {
        return std::make_unique<x_sample::XClient>(x_sample::XAccess{.key = key}, cancel);
    };
    options.report = [log](const std::string& message) { log.warn(message); };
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
    support::Expected<access::PublicEntrance> entrance =
        access::read_public_entrance(support::read_environment);
    if (!entrance) {
        log.error(entrance.error().message);
        return 1;
    }
    // ログインを出すのは、公開の URL を持つ viewer だけ
    support::Expected<std::optional<login::LoginConfig>> login_config =
        std::optional<login::LoginConfig>();
    if (is_viewer && entrance->origin)
        login_config = login::read_login_config(support::read_environment);
    if (!login_config) {
        log.error(login_config.error().message);
        return 1;
    }
    std::optional<login::LoginService> login;
    if (*login_config) login.emplace(**login_config);
    login::LoginService* const login_service = login ? &*login : nullptr;
    log.info(std::string("Cernere login: ") +
             (login ? login->config.cernere_public_url : std::string("off")));
    const support::Expected<access::Gate> gate =
        make_gate(std::move(entrance).value(), is_viewer, login_service, log);
    if (!gate) {
        log.error(gate.error().message);
        return 1;
    }
    store::ConnectionPool database(config->data_dir);
    (void)database.borrow(); // 表をそろえる。開けなければ、ここで止まる
    std::optional<crawl::CrawlWorker> crawler;
    std::optional<replica::ReplicaPuller> puller;
    std::optional<analysis::AnalysisWorker> analyst;
    std::optional<research::ResearchBoard> research_board;
    std::optional<x_sample::XBoard> x_board;
    std::optional<research::ResearchWorker> researcher; // analyst を使うので、後に置く
    std::optional<x_sample::XWorker> x_taker;           // これも analyst を使う
    if (is_viewer) {
        puller.emplace(puller_options(*config, log));
    } else {
        crawler.emplace(crawler_options(config->data_dir, log));
        analyst.emplace(analysis::WorkerOptions{
            .data_dir = config->data_dir,
            .report = [log](const std::string& message) { log.warn(message); }});
        const auto concordia = grok::read_concordia_access(support::read_environment);
        research_board.emplace(config->data_dir,
                               concordia ? std::string() : concordia.error().message);
        researcher.emplace(research_options(
            config->data_dir, *analyst, concordia ? std::optional(*concordia) : std::nullopt, log));
    }
    if (analyst) {
        support::Expected<std::string> key = x_sample::read_x_key(support::read_environment);
        x_board.emplace(config->data_dir, key ? std::string() : key.error().message);
        if (key)
            x_taker.emplace(x_options(config->data_dir, *analyst, std::move(key).value(), log));
    }
    const app::PersonalRunner run_personal =
        login ? app::personal_runner(*login) : app::PersonalRunner();
    app::ViewCache views;
    app::TrendApi trend({.database = database,
                         .gate = *gate,
                         .views = views,
                         .crawler = crawler ? &*crawler : nullptr,
                         .run_personal = run_personal});
    app::ScreenApiOptions screen_options{.database = database,
                                         .gate = *gate,
                                         .views = views,
                                         .login = login_service,
                                         .run_personal = run_personal,
                                         .is_busy = [&] { return crawler && crawler->is_busy(); },
                                         .latest_outlook = {},
                                         .research = research_board ? &*research_board : nullptr,
                                         .x = x_board ? &*x_board : nullptr};
    if (analyst) screen_options.latest_outlook = [&] { return analyst->latest(); };
    app::ScreenApi screens(std::move(screen_options));
    std::vector<portus::RouteDef> api_routes = trend.routes();
    std::ranges::move(screens.routes(), std::back_inserter(api_routes));
    std::ranges::move(app::session_routes(*gate, login_service), std::back_inserter(api_routes));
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
        if (login) login->client.stop();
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
    if (transfer::is_transfer_command(arguments[0]))
        return transfer_data(arguments[0], arguments.subspan(1));
    if (morning::is_morning_command(arguments[0]))
        return show_result(arguments[0],
                           morning::run_morning_command(arguments[0], arguments.subspan(1),
                                                        support::current_time()));
    (void)std::fputs(
        "usage: tendentia-server [migrate --data <dir> | data-export | data-import | "
        "memoria-export | morning-summary | audience-compare]\n",
        stderr);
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
