// Domain: trend-analysis
#include "morning/evidence_sites.h"

#include "morning/insertion_map.h"
#include "morning/report_text.h"

#include <portus/web/net/web_url.hpp>
#include <portus/web/text/lower_case.hpp>

#include <algorithm>
#include <tuple>
#include <utility>

namespace tendentia::morning {
namespace {

bool is_x_host(std::string_view host) {
    for (const std::string_view name : {"x.com", "twitter.com"}) {
        if (host == name) return true;
        if (!host.ends_with(name)) continue;
        const std::string_view before = host.substr(0, host.size() - name.size());
        // 前に付くのは、1 段の名前だけ (mobile.x.com)
        if (before.size() > 1 && before.ends_with('.') &&
            !before.substr(0, before.size() - 1).contains('.'))
            return true;
    }
    return false;
}

// 根拠の URL ごとに、媒体のホスト名と分野を渡す。途中で切れた URL は飛ばす
template <class Visit>
void for_each_evidence(const DailyReport& report, Visit visit) {
    for (const ReportEntry& entry : report.entries) {
        for (const EvidenceLine& source : entry.sources) {
            if (!source.is_evidence) continue;
            for (const std::string& url : source.urls) {
                std::string host = portus::web::net::host_name_of(url);
                if (host.starts_with("www.")) host.erase(0, 4);
                if (!host.empty()) visit(host, entry.genre);
            }
        }
    }
}

// at から X の URL が始まれば、その長さ。無ければ 0
std::size_t x_url_at(std::u32string_view text, std::size_t at) {
    if (text[at] != U'h' && text[at] != U'H') return 0;
    constexpr std::size_t kLongestStart = 90; // https:// と、ホスト名の 1 段と、twitter.com/
    const std::string start = portus::web::js::to_lower_case(utf8(text.substr(at, kLongestStart)));
    const std::string_view rest(start);
    const std::size_t scheme = rest.starts_with("https://")  ? 8
                               : rest.starts_with("http://") ? 7
                                                             : 0;
    if (scheme == 0) return 0;
    const std::size_t slash = rest.find('/', scheme);
    if (slash == std::string_view::npos || !is_x_host(rest.substr(scheme, slash - scheme)))
        return 0;
    std::size_t end = at;
    while (end < text.size() && !is_js_space(text[end])) ++end;
    return end - at;
}

// at から @ と 2 文字以上の名前が始まれば、その長さ。無ければ 0
std::size_t account_at(std::u32string_view text, std::size_t at) {
    constexpr std::size_t kShortest = 3;
    if (text[at] != U'@' && text[at] != U'＠') return 0;
    std::size_t end = at + 1;
    while (end < text.size() && (is_latin(text[end]) || is_digit(text[end]) || text[end] == U'_'))
        ++end;
    return end - at >= kShortest ? end - at : 0;
}

std::size_t personal_at(std::u32string_view text, std::size_t at) {
    return std::max(x_url_at(text, at), account_at(text, at));
}

// 2 つ以上続いた空白を、1 つにする
std::u32string with_single_gaps(std::u32string_view text) {
    std::u32string out;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = at;
        while (end < text.size() && is_js_space(text[end])) ++end;
        if (end - at >= 2) {
            out += U' ';
            at = end;
        } else {
            out += text[at++];
        }
    }
    return out;
}

} // namespace

SourceCount count_sources(const DailyReport& report) {
    SourceCount count;
    for_each_evidence(report, [&count](const std::string& host, const std::string&) {
        ++(is_x_host(host) ? count.x : count.web);
    });
    return count;
}

std::vector<Publication> top_publications(std::span<const DailyReport> reports, std::size_t limit) {
    InsertionMap<Publication> publications;
    for (const DailyReport& report : reports) {
        for_each_evidence(report, [&](const std::string& host, const std::string& genre) {
            if (is_x_host(host)) return;
            Publication& publication = publications.at_or_new(host);
            publication.host = host;
            ++publication.count;
            if (!std::ranges::contains(publication.genres, genre))
                publication.genres.push_back(genre);
        });
    }
    std::vector<Publication> ranked;
    for (const auto& item : publications.items()) ranked.push_back(item.value);
    std::ranges::sort(ranked, {}, [](const Publication& publication) {
        return std::pair(-publication.count, std::string_view(publication.host));
    });
    if (ranked.size() > limit) ranked.resize(limit);
    return ranked;
}

std::string without_personal(std::string_view text) {
    const std::u32string letters = code_points(text);
    std::u32string kept;
    for (std::size_t at = 0; at < letters.size();) {
        const std::size_t length = personal_at(letters, at);
        if (length == 0) kept += letters[at];
        at += std::max<std::size_t>(length, 1);
    }
    return js_trim(utf8(with_single_gaps(kept)));
}

bool has_personal(std::string_view text) {
    const std::u32string letters = code_points(text);
    for (std::size_t at = 0; at < letters.size(); ++at)
        if (personal_at(letters, at) != 0) return true;
    return false;
}

} // namespace tendentia::morning
