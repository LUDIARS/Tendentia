// Domain: service-runtime
#pragma once
// HTTP の入口。経路の表と、表に無い要求への応答を組み立てる
#include <portus/http.hpp>
#include <portus/log.hpp>

#include <string>

namespace tendentia::app {

struct ServiceConfig {
    std::string version; // /health が返す版
};

[[nodiscard]] portus::HttpServerOptions http_options(const ServiceConfig& config,
                                                     const portus::Logger& log);

} // namespace tendentia::app
