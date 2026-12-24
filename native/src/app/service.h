// Domain: service-runtime
#pragma once
// HTTP の入口。経路の表と、表に無い要求への応答を組み立てる
#include "access/gate.h"
#include "app/trend_api.h"

#include <portus/http.hpp>
#include <portus/log.hpp>

#include <filesystem>
#include <string>

namespace tendentia::app {

struct ServiceOptions {
    std::string version; // /health が返す版
    std::filesystem::path web_dir;
    const access::Gate& gate;
    TrendApi& trend;
};

// options の gate と trend は、サーバーより長く生きること
[[nodiscard]] portus::HttpServerOptions http_options(const ServiceOptions& options,
                                                     const portus::Logger& log);

} // namespace tendentia::app
