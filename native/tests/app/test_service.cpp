// Domain: service-runtime
#include "app/service.h"
#include "testing.h"

#include <portus/event_loop.hpp>
#include <portus/net.hpp>

#include <string>

namespace {

// 空いているポートで本物の HTTP の口を開く
class RunningService {
public:
    RunningService()
        : http_(loop_.loop(),
                tendentia::app::http_options({.version = "9.8.7"}, portus::Logger())) {
        loop_.loop().dispatch_sync([&] { port_ = http_.listen(0); });
    }
    ~RunningService() { http_.close(); }
    RunningService(const RunningService&) = delete;
    RunningService& operator=(const RunningService&) = delete;
    [[nodiscard]] std::string url(const std::string& path) const {
        return "http://127.0.0.1:" + std::to_string(port_) + path;
    }

private:
    portus::LoopThread loop_;
    portus::HttpServer http_;
    int port_ = 0;
};

} // namespace

TENDENTIA_TEST("/health は、Node 版と同じ本文と見出しを返す") {
    const RunningService service;
    const portus::FetchResponse response = portus::fetch(service.url("/health"));
    TENDENTIA_CHECK(response.status == 200);
    TENDENTIA_CHECK_TEXT(response.body, R"({"ok":true,"service":"tendentia","version":"9.8.7"})");
    TENDENTIA_CHECK_TEXT(response.headers.get("content-type"), "application/json");
}
