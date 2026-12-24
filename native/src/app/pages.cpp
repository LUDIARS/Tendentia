// Domain: service-runtime
#include "app/pages.h"

#include "app/reply.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <string>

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

} // namespace

portus::Reply page_reply(const std::filesystem::path& web_dir, std::string_view path) {
    constexpr int kNotFound = 404;
    constexpr int kUnavailable = 503;
    if (path.starts_with("/api/")) return error_reply(kNotFound, "not found");
    const auto* const named = std::ranges::find(kPages, path, &PageView::path);
    const PageView& page = named == kPages.end() ? kPages.front() : *named;
    std::ifstream file(web_dir / page.file, std::ios::binary);
    if (!file) return text_reply(kUnavailable, "画面がビルドされていません (npm run build)");
    return {200,
            std::string(std::istreambuf_iterator<char>(file), {}),
            {{"content-type", std::string(page.type)}, {"cache-control", "no-cache"}}};
}

} // namespace tendentia::app
