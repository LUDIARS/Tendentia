// Domain: service-runtime
#include "app/pages.h"

#include "app/reply.h"
#include "screens/page.h"
#include "support/file_text.h"

#include <algorithm>
#include <array>
#include <optional>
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

std::optional<AssetView> asset_at(std::string_view path) {
    for (const AssetView& asset : kAssets)
        if (asset.path == path) return asset;
    return std::nullopt;
}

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
    const std::optional<AssetView> asset = asset_at(path);
    if (!asset) return revalidated(screens::page(can_edit).str(), "text/html; charset=utf-8");
    std::optional<std::string> body = support::read_file(web_dir / asset->file);
    if (!body) return text_reply(kUnavailable, "画面のファイルがありません (web/)");
    return revalidated(*std::move(body), asset->type);
}

} // namespace tendentia::app
