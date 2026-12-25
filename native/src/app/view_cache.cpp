// Domain: service-runtime
#include "app/view_cache.h"

#include "trend/view_json.h"
#include "trend_store/clicks.h"
#include "trend_store/overview.h"
#include "trend_store/settings.h"
#include "trend_store/tendency.h"

#include <portus/crypto.hpp>
#include <portus/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace tendentia::app {
namespace {

using lapilli::sqlite::Database;
using lapilli::sqlite::Statement;
using portus::Json;

// "最新の id.件数"
std::string table_version(Statement& query) {
    if (!query.step()) return "0.0";
    return std::to_string(query.column_int64(0)) + "." + std::to_string(query.column_int64(1));
}

std::string user_version(Database& database, const std::string& user_id) {
    Statement clicks = database.prepare(
        "SELECT COALESCE(MAX(id), 0), COUNT(*) FROM user_clicks WHERE user_id = ?");
    clicks.bind(1, user_id);
    Statement prefs = database.prepare("SELECT updated_at FROM user_interest WHERE user_id = ?");
    prefs.bind(1, user_id);
    std::string version = "user." + table_version(clicks) + ".";
    return version + (prefs.step() ? prefs.column_text(0) : "-");
}

} // namespace

std::string data_version(Database& database) {
    Statement snapshots =
        database.prepare("SELECT COALESCE(MAX(id), 0), COUNT(*) FROM trend_snapshots");
    Statement settings = database.prepare(
        "SELECT key, value FROM app_settings WHERE key LIKE 'trend_crawler.%' ORDER BY key");
    std::string written;
    while (settings.step()) {
        written += settings.column_text(0) + '\0';
        if (!settings.column_is_null(1)) written += settings.column_text(1);
        written += '\0';
    }
    return table_version(snapshots) + "." + portus::hex(portus::sha256(written));
}

std::string map_version(Database& database, const std::optional<std::string>& user_id,
                        support::UtcTime now) {
    const auto hour = std::chrono::floor<std::chrono::hours>(now).time_since_epoch().count();
    std::string clicks;
    if (user_id) {
        clicks = user_version(database, *user_id);
    } else {
        Statement query =
            database.prepare("SELECT COALESCE(MAX(id), 0), COUNT(*) FROM trend_clicks");
        clicks = "site." + table_version(query);
    }
    return data_version(database) + "|" + clicks + "|" + std::to_string(hour);
}

ViewCache::ViewCache(std::size_t max_bodies) : max_bodies_(max_bodies) {}

std::string ViewCache::overview_body(Database& database, bool is_busy) {
    const std::scoped_lock lock(mutex_);
    const std::string version = data_version(database) + (is_busy ? "|busy" : "|idle");
    return body("overview", version, [&] {
        return Json::object(
                   {{"overview", trend::to_json(*current_overview(database))}, {"busy", is_busy}})
            .dump();
    });
}

std::string ViewCache::map_body(Database& database, const std::optional<std::string>& user_id,
                                bool is_busy, support::UtcTime now) {
    const std::scoped_lock lock(mutex_);
    const std::string version = map_version(database, user_id, now) + (is_busy ? "|busy" : "|idle");
    return body("map:" + user_id.value_or(""), version, [&] {
        return Json::object({{"map", trend::to_json(current_map(database, user_id, now))},
                             {"busy", is_busy}})
            .dump();
    });
}

trend::TrendMap ViewCache::map(Database& database, const std::optional<std::string>& user_id,
                               support::UtcTime now) {
    const std::scoped_lock lock(mutex_);
    return current_map(database, user_id, now);
}

std::shared_ptr<const trend::Overview> ViewCache::overview(Database& database) {
    const std::scoped_lock lock(mutex_);
    return current_overview(database);
}

std::shared_ptr<const trend::Overview> ViewCache::current_overview(Database& database) {
    std::string version = data_version(database);
    if (!overview_ || overview_version_ != version) {
        const support::Expected<trend::CrawlerConfig> config =
            trend_store::load_crawler_config(database);
        if (!config) throw std::runtime_error(config.error().message);
        overview_ =
            std::make_shared<const trend::Overview>(trend_store::build_overview(database, *config));
        overview_version_ = std::move(version);
    }
    return overview_;
}

trend::TrendMap ViewCache::current_map(Database& database,
                                       const std::optional<std::string>& user_id,
                                       support::UtcTime now) {
    const trend::InterestPrefs prefs = user_id ? trend_store::load_user_prefs(database, *user_id)
                                               : trend_store::load_interest_prefs(database);
    const trend::ClickStats clicks = user_id
                                         ? trend_store::user_click_stats(database, *user_id, now)
                                         : trend_store::click_stats(database, now);
    return trend::build_trend_map(*current_overview(database), prefs, clicks);
}

std::string ViewCache::body(const std::string& name, const std::string& version,
                            const std::function<std::string()>& build) {
    const auto found = std::ranges::find(bodies_, name, &Body::name);
    if (found != bodies_.end() && found->version == version) {
        bodies_.splice(bodies_.end(), bodies_, found);
        return found->text;
    }
    std::string text = build();
    if (found != bodies_.end()) bodies_.erase(found);
    bodies_.push_back({.name = name, .version = version, .text = text});
    if (bodies_.size() > max_bodies_) bodies_.pop_front();
    return text;
}

} // namespace tendentia::app
