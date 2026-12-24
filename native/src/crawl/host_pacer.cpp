// Domain: trend-crawler
#include "crawl/host_pacer.h"

#include <portus/web/net/web_url.hpp>

#include <utility>

namespace tendentia::crawl {
namespace {

std::string host_of(const std::string& url) {
    std::string host = portus::web::net::host_name_of(url);
    return host.empty() ? url : host;
}

} // namespace

std::chrono::milliseconds host_gap(std::string_view host, std::chrono::milliseconds default_gap) {
    constexpr std::chrono::milliseconds kRedditGap{15'000}; // 無認証の取得に厳しい
    return host == "www.reddit.com" ? kRedditGap : default_gap;
}

HostPacer::HostPacer(Sleep sleep, Clock clock, std::chrono::milliseconds default_gap)
    : sleep_(std::move(sleep)), clock_(std::move(clock)), default_gap_(default_gap) {}

bool HostPacer::wait_for(const std::string& url) {
    const std::string host = host_of(url);
    if (const auto last = last_visit_.find(host); last != last_visit_.end()) {
        const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
            last->second + host_gap(host, default_gap_) - clock_());
        if (remaining.count() > 0 && !sleep_(remaining)) return false;
    }
    last_visit_.insert_or_assign(host, clock_());
    return true;
}

std::vector<trend::Source> interleave_by_host(std::vector<trend::Source> sources) {
    std::vector<std::vector<trend::Source>> queues; // サイトが初めて出た順
    std::map<std::string, std::size_t, std::less<>> index;
    for (trend::Source& source : sources) {
        const auto [place, is_new] = index.try_emplace(host_of(source.url), queues.size());
        if (is_new) queues.emplace_back();
        queues[place->second].push_back(std::move(source));
    }
    std::vector<trend::Source> ordered;
    for (std::size_t round = 0; ordered.size() < sources.size(); ++round) {
        for (std::vector<trend::Source>& queue : queues) {
            if (round < queue.size()) ordered.push_back(std::move(queue[round]));
        }
    }
    return ordered;
}

} // namespace tendentia::crawl
