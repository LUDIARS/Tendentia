// Domain: trend-crawler
#pragma once
// 同じサイトへ続けて取りに行かない。1 つのサイトに取得元がいくつもあるので、続けると 429 で断られる
#include "trend/types.h"

#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::crawl {

// 待てたら true。途中で止められたら false
using Sleep = std::function<bool(std::chrono::milliseconds)>;
using Clock = std::function<std::chrono::steady_clock::time_point()>;

inline constexpr std::chrono::milliseconds kDefaultHostGap{3'000};

[[nodiscard]] std::chrono::milliseconds host_gap(std::string_view host,
                                                 std::chrono::milliseconds default_gap);

class HostPacer {
public:
    explicit HostPacer(Sleep sleep, Clock clock = std::chrono::steady_clock::now,
                       std::chrono::milliseconds default_gap = kDefaultHostGap);

    // 前に同じサイトへ行ってから間隔が足りなければ待ち、これから行く時刻を覚える。止められたら
    // false
    [[nodiscard]] bool wait_for(const std::string& url);

private:
    Sleep sleep_;
    Clock clock_;
    std::chrono::milliseconds default_gap_;
    std::map<std::string, std::chrono::steady_clock::time_point, std::less<>> last_visit_;
};

// 同じサイトが続かないように、サイトごとの列から 1 件ずつ順に取り出す
[[nodiscard]] std::vector<trend::Source> interleave_by_host(std::vector<trend::Source> sources);

} // namespace tendentia::crawl
