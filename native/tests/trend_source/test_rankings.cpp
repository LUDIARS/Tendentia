// Domain: trend-crawler
#include "golden.h"
#include "testing.h"
#include "trend_source/fetch_source.h"
#include "trend_source/ranking.h"

#include <portus/json.hpp>

namespace {

using namespace tendentia::trend_source;
namespace support = tendentia::support;
namespace trend = tendentia::trend;
using portus::Json;

Json or_null(const std::optional<std::string>& text) { return text ? Json(*text) : Json(); }

Json to_json(const support::Expected<Ranking>& ranking) {
    if (!ranking) return Json::object({{"error", ranking.error().message}});
    Json items = Json::array();
    for (const trend::RawItem& item : *ranking) {
        items.push_back(Json::object({{"rank", item.rank},
                                      {"title", item.title},
                                      {"subtitle", or_null(item.subtitle)},
                                      {"url", or_null(item.url)},
                                      {"metric", or_null(item.metric)}}));
    }
    return Json::object({{"items", std::move(items)}});
}

support::UtcTime morning() { return support::time_from_iso("2026-10-14T01:00:00.000Z").value(); }

} // namespace

TENDENTIA_TEST("取得元 7 種類: 頼む先も、できる一覧も、失敗の文も Node 版と同じ") {
    const Json cases = tendentia::testing::read_golden("trend_source/golden/sources.json");
    TENDENTIA_CHECK(!cases.items().empty());
    for (const Json& written : cases.items()) {
        Json requests = Json::array();
        const auto answer = [&](const std::string& url) -> support::Expected<std::string> {
            const Json* page = written.at("pages").find(url);
            if (page == nullptr) return support::failure("HTTP 404 ");
            if (page->is_object()) return support::failure(page->at("error").as_string());
            return page->as_string();
        };
        const PageAccess pages{.get =
                                   [&](const std::string& url, std::string_view accept) {
                                       requests.push_back(Json::array({"GET", url, accept}));
                                       return answer(url);
                                   },
                               .post =
                                   [&](const std::string& url, const std::string& json) {
                                       requests.push_back(Json::array({"POST", url, json}));
                                       return answer(url);
                                   }};
        const trend::Source source{
            .id = "s",
            .name = "S",
            .genre = trend::Genre::General,
            .kind = trend::source_kind_from_id(written.at("kind").as_string()).value(),
            .url = written.at("url").as_string()};
        const auto ranking = fetch_source(
            source, static_cast<std::size_t>(written.at("limit").as_number()), morning(), pages);
        const std::string name = written.at("name").as_string() + ": ";
        TENDENTIA_CHECK_TEXT(
            name + tendentia::testing::first_difference(to_json(ranking), written.at("expected")),
            name);
        TENDENTIA_CHECK_TEXT(
            name + tendentia::testing::first_difference(requests, written.at("requests")), name);
    }
}

TENDENTIA_TEST("公開でないアドレスへは、つながずに断る") {
    const PageAccess pages = public_pages(nullptr);
    for (const char* url :
         {"http://127.0.0.1:1/feed", "http://169.254.169.254/latest", "file:///etc/hosts"})
        TENDENTIA_CHECK(!pages.get(url, "*/*"));
}
