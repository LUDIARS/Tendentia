// Domain: service-runtime
#pragma once
// HTTP の入口。経路の表と、表に無い要求への応答を組み立てる
#include "access/gate.h"

#include <portus/http.hpp>
#include <portus/log.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace tendentia::app {

struct ServiceOptions {
    std::string version; // /health が返す版
    std::filesystem::path web_dir;
    const access::Gate& gate;
    std::vector<portus::RouteDef> api_routes; // 入口の判定は、それぞれの経路が行う
};

// gate と、api_routes が使うものは、サーバーより長く生きること
[[nodiscard]] portus::HttpServerOptions http_options(ServiceOptions options,
                                                     const portus::Logger& log);

} // namespace tendentia::app
