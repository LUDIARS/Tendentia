// Domain: trend-crawler
#include "trend/crawler_config.h"

#include "trend/default_sources.h"

#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <iterator>
#include <set>
#include <string>
#include <utility>

namespace tendentia::trend {
namespace {

using portus::Json;
using portus::web::js::ShapeChecker;
using portus::web::js::Spot;

constexpr std::size_t kMaxNameLength = 80;
constexpr std::string_view kSourceIdPattern = "/^[a-zA-Z0-9_-]+$/";

bool is_ascii_alnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool is_source_id(std::string_view id) {
    return !id.empty() && std::ranges::all_of(
                              id, [](char c) { return is_ascii_alnum(c) || c == '_' || c == '-'; });
}

// /^[a-z-]+\.wikipedia\.org$/
bool is_wikipedia_host(std::string_view host) {
    constexpr std::string_view kDomain = ".wikipedia.org";
    if (!host.ends_with(kDomain)) return false;
    host.remove_suffix(kDomain.size());
    return !host.empty() &&
           std::ranges::all_of(host, [](char c) { return (c >= 'a' && c <= 'z') || c == '-'; });
}

void refuse(ShapeChecker& check, const Spot& at, std::string message) {
    check.add({{"code", "custom"}}, at, std::move(message));
}

// 型と選択肢の間違いが from より後ろにあるか。あれば、値どうしの決まりは確かめない (zod と同じ)
bool has_wrong_type(const ShapeChecker& check, std::size_t from) {
    return std::ranges::any_of(
        check.issues().begin() + static_cast<std::ptrdiff_t>(from), check.issues().end(),
        [](const Json& issue) {
            const std::string& code = issue.at("code").as_string();
            return code == "invalid_type" || code == "invalid_value" ||
                   (code == "invalid_format" && issue.at("format").as_string() == "url");
        });
}

void check_official_host(const Source& source, const Spot& at, ShapeChecker& check) {
    const std::string host = portus::web::net::host_name_of(source.url);
    if (source.kind == SourceKind::AppleTop && host != "rss.marketingtools.apple.com" &&
        host != "rss.applemarketingtools.com") {
        refuse(check, at, "Apple のランキング URL (rss.marketingtools.apple.com) が必要です");
    }
    if (source.kind == SourceKind::NarouRanking && host != "api.syosetu.com") {
        refuse(check, at, "小説家になろう API (api.syosetu.com/novelapi/api/) の URL が必要です");
    }
    if (source.kind == SourceKind::WikipediaTop && !is_wikipedia_host(host))
        refuse(check, at, "https://<言語>.wikipedia.org 形式の URL が必要です");
}

Source read_source(const Spot& at, ShapeChecker& check) {
    const std::size_t issues_before = check.issues().size();
    Source source;
    if (!check.object(at)) return source;
    const Spot id = at.key("id");
    source.id = check.text(id, {.min = 1, .max = kMaxNameLength, .is_trimmed = true}).as_string();
    if (id.value() != nullptr && id.value()->is_string() && !is_source_id(source.id)) {
        check.add({{"origin", "string"},
                   {"code", "invalid_format"},
                   {"format", "regex"},
                   {"pattern", kSourceIdPattern}},
                  id, "Invalid string: must match pattern " + std::string(kSourceIdPattern));
    }
    source.name = check.text(at.key("name"), {.min = 1, .max = kMaxNameLength, .is_trimmed = true})
                      .as_string();
    source.genre = genre_from_id(check.choice(at.key("genre"), genre_ids()).as_string())
                       .value_or(Genre::General);
    source.kind = source_kind_from_id(check.choice(at.key("kind"), source_kind_ids()).as_string())
                      .value_or(SourceKind::Rss);
    const Spot url = at.key("url");
    source.url = check.web_url(url, "http(s) URL required").as_string();
    source.is_enabled = check.boolean(at.key("enabled")).as_bool();
    if (!has_wrong_type(check, issues_before)) check_official_host(source, url, check);
    return source;
}

void check_unique_ids(const CrawlerConfig& config, const Spot& sources, ShapeChecker& check) {
    std::set<std::string_view> ids;
    for (std::size_t i = 0; i < config.sources.size(); ++i) {
        if (ids.insert(config.sources[i].id).second) continue;
        const Spot source = sources.item(i);
        refuse(check, source.key("id"), "duplicate source id");
    }
}

int whole_number(const Spot& at, int min, int max, ShapeChecker& check) {
    const double number = check
                              .number(at, {.is_integer = true,
                                           .min = static_cast<double>(min),
                                           .max = static_cast<double>(max)})
                              .as_number();
    // 範囲の外の値は間違いとして残っている。ここでは int に収めるだけ
    return static_cast<int>(std::clamp(number, static_cast<double>(min), static_cast<double>(max)));
}

} // namespace

CrawlerConfig default_crawler_config() {
    CrawlerConfig config{.defaults_version = current_defaults_version(), .sources = {}};
    for (const DefaultSourceRelease& release : default_source_releases())
        std::ranges::copy(release.sources, std::back_inserter(config.sources));
    return config;
}

std::optional<CrawlerConfig> read_crawler_config(const Json& written, ShapeChecker& check) {
    constexpr int kMaxIntervalHours = 24;
    constexpr int kMaxRetentionDays = 365;
    const Spot root(written);
    if (!check.object(root)) return std::nullopt;

    CrawlerConfig config;
    const Spot version = root.key("defaultsVersion");
    if (version.value() != nullptr)
        config.defaults_version = whole_number(version, 0, current_defaults_version(), check);
    config.is_enabled = check.boolean(root.key("enabled")).as_bool();
    config.interval_hours = whole_number(root.key("intervalHours"), 1, kMaxIntervalHours, check);
    config.items_per_source =
        whole_number(root.key("itemsPerSource"), 1, kMaxItemsPerSource, check);
    config.retention_days = whole_number(root.key("retentionDays"), 1, kMaxRetentionDays, check);

    const Spot sources = root.key("sources");
    if (check.array(sources)) {
        const std::size_t count = sources.value()->items().size();
        if (count > kMaxSources) {
            check.add(
                {{"origin", "array"},
                 {"code", "too_big"},
                 {"maximum", kMaxSources},
                 {"inclusive", true}},
                sources,
                "Too big: expected array to have <=" + std::to_string(kMaxSources) + " items");
            return std::nullopt;
        }
        for (std::size_t i = 0; i < count; ++i)
            config.sources.push_back(read_source(sources.item(i), check));
        if (!has_wrong_type(check, 0)) check_unique_ids(config, sources, check);
    }
    if (!check.passed()) return std::nullopt;
    return config;
}

Json to_json(const CrawlerConfig& config) {
    Json sources = Json::array();
    for (const Source& source : config.sources) {
        sources.push_back(Json::object({{"id", source.id},
                                        {"name", source.name},
                                        {"genre", genre_id(source.genre)},
                                        {"kind", source_kind_id(source.kind)},
                                        {"url", source.url},
                                        {"enabled", source.is_enabled}}));
    }
    return Json::object({{"defaultsVersion", config.defaults_version},
                         {"enabled", config.is_enabled},
                         {"intervalHours", config.interval_hours},
                         {"itemsPerSource", config.items_per_source},
                         {"retentionDays", config.retention_days},
                         {"sources", std::move(sources)}});
}

CrawlerConfig with_new_default_sources(CrawlerConfig config) {
    if (config.defaults_version >= current_defaults_version()) return config;
    std::set<std::string, std::less<>> ids;
    for (const Source& source : config.sources) ids.insert(source.id);
    for (const DefaultSourceRelease& release : default_source_releases()) {
        if (release.version <= config.defaults_version) continue;
        for (const Source& source : release.sources) {
            if (config.sources.size() < kMaxSources && !ids.contains(source.id))
                config.sources.push_back(source);
        }
    }
    config.defaults_version = current_defaults_version();
    return config;
}

const Source* find_source(const CrawlerConfig& config, std::string_view id) {
    const auto found = std::ranges::find(config.sources, id, &Source::id);
    return found == config.sources.end() ? nullptr : &*found;
}

} // namespace tendentia::trend
