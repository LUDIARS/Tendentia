// Domain: trend-crawler
#include "trend_store/settings.h"

#include "trend/default_sources.h"
#include "trend/interest_shape.h"

#include <portus/json.hpp>
#include <portus/web/text/shape_check.hpp>

#include <utility>

namespace tendentia::trend_store {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;
using portus::web::js::ShapeChecker;

std::optional<Json> parse_json(std::string_view text) {
    try {
        return Json::parse(text);
    } catch (const portus::JsonError&) {
        return std::nullopt;
    }
}

} // namespace

std::optional<std::string> read_setting(Database& database, std::string_view key) {
    return database.prepare("SELECT value FROM app_settings WHERE key = ?")
        .bind_all(key)
        .first([](const Statement& row) { return row.column_optional<std::string>(0); })
        .value_or(std::nullopt);
}

void write_setting(Database& database, std::string_view key, std::string_view value) {
    database
        .prepare(
            "INSERT INTO app_settings (key, value) VALUES (?, ?) "
            "ON CONFLICT(key) DO UPDATE SET value = excluded.value")
        .bind_all(key, value)
        .run();
}

support::Expected<trend::CrawlerConfig> load_crawler_config(Database& database) {
    const std::optional<std::string> text = read_setting(database, kConfigKey);
    if (!text) return trend::default_crawler_config();
    const std::optional<Json> written = parse_json(*text);
    if (!written) return support::failure("trend_crawler.config is not valid JSON");
    ShapeChecker check;
    std::optional<trend::CrawlerConfig> config = trend::read_crawler_config(*written, check);
    if (!config) return support::failure("trend_crawler.config is invalid: " + check.message());
    return trend::with_new_default_sources(*std::move(config));
}

trend::CrawlerConfig save_crawler_config(Database& database, trend::CrawlerConfig config) {
    config.defaults_version = trend::current_defaults_version();
    write_setting(database, kConfigKey, trend::to_json(config).dump());
    return config;
}

std::optional<trend::InterestPrefs> parse_interest_prefs(std::string_view text) {
    const std::optional<Json> written = parse_json(text);
    if (!written) return std::nullopt;
    ShapeChecker check;
    return trend::read_interest_prefs(*written, check);
}

trend::InterestPrefs load_interest_prefs(Database& database) {
    const std::optional<std::string> text = read_setting(database, kInterestKey);
    if (!text) return {};
    return parse_interest_prefs(*text).value_or(trend::InterestPrefs{});
}

trend::InterestPrefs save_interest_prefs(Database& database, const trend::InterestPrefs& prefs) {
    trend::InterestPrefs saved = trend::without_repeated_keywords(prefs);
    write_setting(database, kInterestKey, trend::to_json(saved).dump());
    return saved;
}

} // namespace tendentia::trend_store
