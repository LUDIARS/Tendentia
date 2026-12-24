// Domain: service-runtime
#include "runtime/config.h"
#include "support/path_text.h"
#include "testing.h"

#include <map>

namespace {

using tendentia::runtime::read_runtime_config;
using tendentia::runtime::Role;
using tendentia::support::path_from_utf8;

const std::filesystem::path kRoot = std::filesystem::path("repo");

auto read(std::map<std::string, std::string> values) {
    return read_runtime_config(
        [values = std::move(values)](const char* name) -> std::optional<std::string> {
            const auto found = values.find(name);
            if (found == values.end()) return std::nullopt;
            return found->second;
        },
        kRoot);
}

std::string error_of(std::map<std::string, std::string> values) {
    const auto config = read(std::move(values));
    return config ? "" : config.error().message;
}

} // namespace

TENDENTIA_TEST("ポートは必須で、1〜65535 の整数だけを受ける") {
    for (const char* bad : {"", "abc", "0", "65536", "44.5", "-1", "Infinity"}) {
        TENDENTIA_CHECK_TEXT(error_of({{"TENDENTIA_PORT", bad}}),
                             "TENDENTIA_PORT が未設定か不正です (Excubitor catalog から渡す)");
    }
    TENDENTIA_CHECK(!read({}));
    // Node 版の Number() と同じく、前後の空白と指数も数として読む
    for (const char* good : {"4450", " 4450 ", "4.45e3", "0x1162"}) {
        const auto config = read({{"TENDENTIA_PORT", good}});
        TENDENTIA_CHECK(config && config->port == 4450);
    }
}

TENDENTIA_TEST("既定は、この端末だけで待つ collector で、data はリポの直下") {
    const auto config = read({{"TENDENTIA_PORT", "4450"}, {"TENDENTIA_HOST", "  "}});
    TENDENTIA_CHECK(config && config->role == Role::Collector);
    TENDENTIA_CHECK(config && !config->upstream_url);
    TENDENTIA_CHECK(config && config->host == "127.0.0.1");
    TENDENTIA_CHECK(config && config->data_dir == kRoot / "data");
}

TENDENTIA_TEST("データの置き場所は、絶対と相対の両方を受ける") {
    const auto relative = read({{"TENDENTIA_PORT", "1"}, {"TENDENTIA_DATA_DIR", " 別の data "}});
    TENDENTIA_CHECK(relative && relative->data_dir == kRoot / path_from_utf8("別の data"));
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "td";
    const auto absolute = read({{"TENDENTIA_PORT", "1"}, {"TENDENTIA_DATA_DIR", folder.string()}});
    TENDENTIA_CHECK(absolute && absolute->data_dir == folder);
}

TENDENTIA_TEST("viewer は、写しの元の https の URL が要る") {
    const std::map<std::string, std::string> viewer{{"TENDENTIA_PORT", "4451"},
                                                    {"TENDENTIA_ROLE", "viewer"}};
    TENDENTIA_CHECK_TEXT(
        error_of(viewer),
        "viewer には TENDENTIA_UPSTREAM_URL (本社の Tendentia の https URL) が必要です");
    auto plain = viewer;
    plain["TENDENTIA_UPSTREAM_URL"] = "http://upstream.example";
    TENDENTIA_CHECK_TEXT(error_of(plain), "TENDENTIA_UPSTREAM_URL は https で指定してください");
    auto good = viewer;
    good["TENDENTIA_UPSTREAM_URL"] = " https://Upstream.example/path?x=1 ";
    const auto config = read(good);
    TENDENTIA_CHECK(config && config->role == Role::Viewer);
    TENDENTIA_CHECK(config && config->upstream_url == "https://upstream.example");
}

TENDENTIA_TEST("知らない役割は断る") {
    TENDENTIA_CHECK_TEXT(error_of({{"TENDENTIA_PORT", "1"}, {"TENDENTIA_ROLE", "both"}}),
                         "TENDENTIA_ROLE は collector か viewer で指定してください");
}
