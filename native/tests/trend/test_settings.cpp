// Domain: trend-crawler
#include "golden.h"
#include "testing.h"
#include "trend/crawler_config.h"
#include "trend/default_sources.h"
#include "trend/interest_shape.h"

#include <portus/web/text/shape_check.hpp>

#include <set>

namespace {

using namespace tendentia::trend;
using portus::Json;
using portus::web::js::ShapeChecker;

// 読めたら JSON に戻したもの、違えば null
Json read_back(const std::string& kind, const Json& input, ShapeChecker& check) {
    if (kind == "config") {
        const auto config = read_crawler_config(input, check);
        return config ? to_json(*config) : Json();
    }
    if (kind == "prefs") {
        const auto prefs = read_interest_prefs(input, check);
        return prefs ? to_json(*prefs) : Json();
    }
    const auto click = read_click_input(input, check);
    if (!click) return {};
    Json out = Json::object(
        {{"key", click->key}, {"genre", genre_id(click->genre)}, {"sourceId", click->source_id}});
    if (click->title) out.set("title", *click->title);
    return out;
}

} // namespace

TENDENTIA_TEST("設定と要求の形: 通る値も、間違いの一覧と文も Node 版と同じ") {
    const Json cases = tendentia::testing::read_golden("trend/golden/shapes.json");
    TENDENTIA_CHECK(!cases.items().empty());
    for (const Json& shape : cases.items()) {
        const std::string where =
            shape.at("kind").as_string() + " " + shape.at("input").dump().substr(0, 200);
        ShapeChecker check;
        const Json value = read_back(shape.at("kind").as_string(), shape.at("input"), check);
        const bool is_valid = shape.find("value") != nullptr;
        TENDENTIA_CHECK_TEXT(
            where + tendentia::testing::first_difference(is_valid ? value : Json(check.issues()),
                                                         shape.at(is_valid ? "value" : "issues")),
            where);
        if (!is_valid) TENDENTIA_CHECK_TEXT(check.message(), shape.at("message").as_string());
    }
}

TENDENTIA_TEST("URL として読めない取得先は、間違いとして断る") {
    CrawlerConfig config = default_crawler_config();
    config.sources.front().url = "nope";
    ShapeChecker check;
    TENDENTIA_CHECK(!read_crawler_config(to_json(config), check));
    TENDENTIA_CHECK_TEXT(check.issues().front().at("message").as_string(), "Invalid URL");
}

TENDENTIA_TEST("既定の取得先は、自分の決まりを通り、消した古い既定は戻らない") {
    const CrawlerConfig defaults = default_crawler_config();
    ShapeChecker check;
    TENDENTIA_CHECK(read_crawler_config(to_json(defaults), check) == defaults);

    CrawlerConfig old = defaults;
    old.sources = {default_source_releases().front().sources.at(1)};
    old.defaults_version = current_defaults_version() - 1;
    const CrawlerConfig upgraded = with_new_default_sources(old);
    TENDENTIA_CHECK(upgraded.defaults_version == current_defaults_version());
    TENDENTIA_CHECK(upgraded.sources.size() == 1 + default_source_releases().back().sources.size());
    TENDENTIA_CHECK(with_new_default_sources(upgraded) == upgraded);
}
