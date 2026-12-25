// Domain: trend-analysis
#include "x_sample/x_client.h"

#include <portus/net.hpp>
#include <portus/text.hpp>
#include <portus/web/net/url.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

namespace tendentia::x_sample {
namespace {

using portus::Json;
using std::chrono::hours;
using support::UtcTime;

constexpr int kFirstFailure = 400;

std::string time_text(UtcTime time) {
    constexpr std::size_t kToSeconds = 19; // "2026-12-25T07:00:00"
    return support::iso_text(time).substr(0, kToSeconds) + "Z";
}

std::string search_target(std::string_view path, const std::string& query, const TimeSpan& span) {
    return std::string(path) + "?query=" + portus::web::url::encode_uri_component(query) +
           "&start_time=" + time_text(span.from) + "&end_time=" + time_text(span.until);
}

std::optional<std::int64_t> read_count(const Json& written) {
    const double count = written.as_number();
    if (!written.is_number() || count < 0) return std::nullopt;
    return static_cast<std::int64_t>(count);
}

} // namespace

support::Expected<std::string> read_x_key(const support::EnvironmentLookup& environment) {
    constexpr std::size_t kMinLength = 20;
    const std::optional<std::string> written = environment(std::string(kKeyVariable).c_str());
    std::string key(portus::ecma_trim(written.value_or("")));
    if (key.empty()) return support::failure("X はまだつながっていません (鍵が無い)");
    const bool is_header_text =
        std::ranges::all_of(key, [](char c) { return c > ' ' && c <= '~'; });
    if (key.size() < kMinLength || !is_header_text)
        return support::failure("X はまだつながっていません (鍵の形が違う)");
    return key;
}

XClient::XClient(XAccess access, std::shared_ptr<const std::atomic<bool>> cancel)
    : access_(std::move(access)), cancel_(std::move(cancel)) {}

support::Expected<PostCounts> XClient::count_posts(const std::string& query, UtcTime until) {
    const auto answer = get(search_target("/2/tweets/counts/recent", query,
                                          {.from = until - hours(48), .until = until}) +
                            "&granularity=hour");
    if (!answer) return support::Unexpected(answer.error());
    return read_counts(*answer, until);
}

support::Expected<std::vector<SampledPost>> XClient::sample_posts(const std::string& query,
                                                                  const TimeSpan& span, int size) {
    const auto answer = get(search_target("/2/tweets/search/recent", query, span) +
                            "&max_results=" + std::to_string(size) +
                            "&expansions=author_id&user.fields=description");
    if (!answer) return support::Unexpected(answer.error());
    return read_posts(*answer);
}

support::Expected<Json> XClient::get(const std::string& target) const {
    constexpr int kTimeoutMs = 30'000;
    constexpr std::size_t kMaxBytes = 4 * 1024 * 1024;
    portus::FetchRequest request;
    request.headers = {{"Authorization", "Bearer " + access_.key}, {"Accept", "application/json"}};
    request.timeout_ms = kTimeoutMs;
    request.max_response_bytes = kMaxBytes;
    request.cancel = cancel_;
    try {
        const portus::FetchResponse response = portus::fetch(access_.url + target, request);
        if (response.status >= kFirstFailure)
            return support::failure("X に断られました (HTTP " + std::to_string(response.status) +
                                    ")");
        return Json::parse(response.body);
    } catch (const portus::FetchError&) { // 理由に宛先が入るので、そのままは出さない
        return support::failure("X に届きません");
    } catch (const portus::JsonError&) {
        return support::failure("X の応答が JSON ではありません");
    }
}

std::string topic_query(std::string_view title) {
    std::string name(title);
    std::ranges::replace_if(name, [](char c) { return c == '"' || c == '\\' || c == '\n'; }, ' ');
    return "\"" + name + "\" lang:ja -is:retweet";
}

std::string usual_query() {
    return "(今日 OR 明日 OR 昨日 OR これ OR それ OR 私 OR 人 OR 時間) lang:ja -is:retweet";
}

support::Expected<PostCounts> read_counts(const Json& answer, UtcTime until) {
    const Json& buckets = answer.at("data");
    if (!buckets.is_array()) return support::failure("X の件数の応答が、決まった形ではありません");
    PostCounts counts;
    for (const Json& bucket : buckets.items()) {
        const auto start = support::time_from_iso(bucket.at("start").as_string());
        // 資料では post_count。前の名前の tweet_count で返ることもある
        auto count = read_count(bucket.at("post_count"));
        if (!count) count = read_count(bucket.at("tweet_count"));
        if (!start || !count) return support::failure("X の件数の応答が、決まった形ではありません");
        (*start >= until - hours(24) ? counts.last_day : counts.day_before) += *count;
    }
    return counts;
}

support::Expected<std::vector<SampledPost>> read_posts(const Json& answer) {
    std::map<std::string, std::string> profiles;
    for (const Json& user : answer.at("includes").at("users").items())
        profiles[user.at("id").as_string()] = user.at("description").as_string();
    if (const Json& count = answer.at("meta").at("result_count"); !count.is_number())
        return support::failure("X の検索の応答が、決まった形ではありません");
    std::vector<SampledPost> posts;
    for (const Json& post : answer.at("data").items()) {
        const std::string& author = post.at("author_id").as_string();
        if (author.empty()) return support::failure("X の検索の応答に、書いた人の番号がありません");
        posts.push_back({.author = author, .profile = profiles[author]});
    }
    return posts;
}

} // namespace tendentia::x_sample
