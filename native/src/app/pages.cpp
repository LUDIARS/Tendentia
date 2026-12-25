// Domain: service-runtime
#include "app/pages.h"

#include "app/reply.h"
#include "screens/page.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace tendentia::app {
namespace {

struct AssetView {
    std::string_view path;
    const char* file;
    std::string_view type;
};
constexpr std::array<AssetView, 3> kAssets{{
    {.path = "/app.js", .file = "app.js", .type = "text/javascript; charset=utf-8"},
    {.path = "/login.js", .file = "login.js", .type = "text/javascript; charset=utf-8"},
    {.path = "/style.css", .file = "style.css", .type = "text/css; charset=utf-8"},
}};

portus::Reply revalidated(std::string body, std::string_view type) {
    return {
        200, std::move(body), {{"content-type", std::string(type)}, {"cache-control", "no-cache"}}};
}

} // namespace

portus::Reply page_reply(const std::filesystem::path& web_dir, std::string_view path,
                         bool can_edit) {
    constexpr int kNotFound = 404;
    constexpr int kUnavailable = 503;
    if (path.starts_with("/api/")) return error_reply(kNotFound, "not found");
    const auto* const asset = std::ranges::find(kAssets, path, &AssetView::path);
    if (asset == kAssets.end())
        return revalidated(screens::page(can_edit).str(), "text/html; charset=utf-8");
    std::ifstream file(web_dir / asset->file, std::ios::binary);
    if (!file) return text_reply(kUnavailable, "画面のファイルがありません (web/)");
    return revalidated(std::string(std::istreambuf_iterator<char>(file), {}), asset->type);
}

} // namespace tendentia::app
