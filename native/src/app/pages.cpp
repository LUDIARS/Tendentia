// Domain: service-runtime
#include "app/pages.h"

#include "app/reply.h"
#include "support/file_text.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

namespace tendentia::app {
namespace {

struct PageView {
    std::string_view path;
    const char* file;
    std::string_view type;
};
constexpr std::array<PageView, 3> kPages{{
    {.path = "/", .file = "index.html", .type = "text/html; charset=utf-8"},
    {.path = "/app.js", .file = "app.js", .type = "text/javascript; charset=utf-8"},
    {.path = "/style.css", .file = "style.css", .type = "text/css; charset=utf-8"},
}};

const PageView& page_at(std::string_view path) {
    for (const PageView& page : kPages)
        if (page.path == path) return page;
    return kPages.front();
}

} // namespace

portus::Reply page_reply(const std::filesystem::path& web_dir, std::string_view path) {
    constexpr int kNotFound = 404;
    constexpr int kUnavailable = 503;
    if (path.starts_with("/api/")) return error_reply(kNotFound, "not found");
    const PageView& page = page_at(path);
    std::optional<std::string> body = support::read_file(web_dir / page.file);
    if (!body) return text_reply(kUnavailable, "画面がビルドされていません (npm run build)");
    return {200,
            *std::move(body),
            {{"content-type", std::string(page.type)}, {"cache-control", "no-cache"}}};
}

} // namespace tendentia::app
