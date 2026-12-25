// Domain: trend-crawler
#include "crawl/crawl.h"

#include "trend_store/clicks.h"
#include "trend_store/settings.h"
#include "trend_store/snapshots.h"

#include <portus/web/text/text.hpp>

#include <algorithm>
#include <chrono>
#include <utility>

namespace tendentia::crawl {
namespace {

using lapilli::sqlite::Database;
using portus::Json;

std::vector<trend::Source> targets_of(const trend::CrawlerConfig& config,
                                      const std::optional<std::string>& only_source_id) {
    std::vector<trend::Source> targets;
    for (const trend::Source& source : config.sources) {
        if (source.is_enabled && (!only_source_id || source.id == *only_source_id))
            targets.push_back(source);
    }
    return interleave_by_host(std::move(targets));
}

trend_store::SnapshotRecord crawl_source(const trend::Source& source, std::size_t limit,
                                         support::UtcTime now, const SourceFetcher& fetch) {
    constexpr std::size_t kMaxErrorUnits = 400;
    trend_store::SnapshotRecord record{.source_id = source.id,
                                       .genre = source.genre,
                                       .fetched_at = support::iso_text(now),
                                       .items = {},
                                       .error = std::nullopt};
    support::Expected<trend_source::Ranking> ranking = fetch(source, limit, now);
    if (!ranking) {
        record.error = portus::web::js::slice_units(ranking.error().message, kMaxErrorUnits);
        return record;
    }
    record.items = std::move(ranking).value();
    if (record.items.size() > limit) record.items.resize(limit);
    if (record.items.empty()) record.error = "一覧が空でした";
    return record;
}

void prune_old_records(Database& database, const trend::CrawlerConfig& config,
                       support::UtcTime now) {
    trend_store::prune_snapshots_before(
        database, support::iso_text(now - std::chrono::days(config.retention_days)));
    const std::string click_cutoff = support::iso_text(now - trend_store::kClickWindow);
    trend_store::prune_clicks_before(database, click_cutoff);
    trend_store::prune_user_clicks_before(database, click_cutoff);
}

} // namespace

Json to_json(const CrawlResult& result) {
    Json failed = Json::array();
    for (const SourceFailure& failure : result.failed) {
        failed.push_back(Json::object({{"sourceId", failure.source_id}, {"error", failure.error}}));
    }
    return Json::object(
        {{"crawledAt", result.crawled_at}, {"ok", result.ok_count}, {"failed", std::move(failed)}});
}

support::Expected<CrawlResult> crawl_trends(Database& database, const CrawlRequest& request,
                                            const SourceFetcher& fetch, HostPacer& pacer) {
    const support::Expected<trend::CrawlerConfig> config =
        trend_store::load_crawler_config(database);
    if (!config) return support::Unexpected(config.error());
    CrawlResult result{.crawled_at = support::iso_text(request.now), .ok_count = 0, .failed = {}};
    const auto limit = static_cast<std::size_t>(config->items_per_source);
    for (const trend::Source& source : targets_of(*config, request.only_source_id)) {
        if (!pacer.wait_for(source.url)) return support::failure("巡回を途中で止めました");
        const trend_store::SnapshotRecord record = crawl_source(source, limit, request.now, fetch);
        trend_store::record_snapshot(database, record);
        if (record.error) {
            result.failed.push_back({.source_id = source.id, .error = *record.error});
        } else {
            ++result.ok_count;
        }
    }
    prune_old_records(database, *config, request.now);
    return result;
}

bool is_crawl_due(const trend::CrawlerConfig& config,
                  const std::optional<std::string>& last_crawled_at, support::UtcTime now,
                  support::UtcTime last_attempt) {
    constexpr std::chrono::minutes kRetryInterval{30};
    if (!config.is_enabled || std::ranges::none_of(config.sources, &trend::Source::is_enabled))
        return false;
    if (now - last_attempt < kRetryInterval) return false;
    if (!last_crawled_at) return true;
    const std::optional<support::UtcTime> last = support::time_from_iso(*last_crawled_at);
    return !last || now - *last >= std::chrono::hours(config.interval_hours);
}

} // namespace tendentia::crawl
