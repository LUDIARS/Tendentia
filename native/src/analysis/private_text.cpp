// Domain: trend-analysis
#include "analysis/private_text.h"

#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace tendentia::analysis {
namespace {

constexpr std::string_view kOpen = "「";
constexpr std::string_view kClose = "」";
constexpr std::size_t kLongQuoteBytes = std::size_t{40} * 3; // かなと漢字で 40 字

bool is_name_char(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }

// "@name"。メールの書き方 (a@b) も、名前が分かるので同じに扱う
bool has_account_name(std::string_view text) {
    for (std::size_t at = text.find('@'); at != std::string_view::npos; at = text.find('@', at + 1))
        if (at + 1 < text.size() && is_name_char(text[at + 1])) return true;
    return false;
}

bool has_x_address(std::string_view text) {
    constexpr std::array<std::string_view, 4> kPlaces{"twitter.com", "t.co/", "nitter.",
                                                      "pic.twitter"};
    if (std::ranges::any_of(kPlaces, [&](std::string_view place) { return text.contains(place); }))
        return true;
    // "x.com" は、"netflix.com" のような別の名前の終わりと分ける
    for (std::size_t at = text.find("x.com"); at != std::string_view::npos;
         at = text.find("x.com", at + 1)) {
        if (at == 0 || (!is_name_char(text[at - 1]) && text[at - 1] != '-')) return true;
    }
    return false;
}

bool has_long_quote(std::string_view text) {
    for (std::size_t open = text.find(kOpen); open != std::string_view::npos;
         open = text.find(kOpen, open + 1)) {
        const std::size_t start = open + kOpen.size();
        const std::size_t close = std::min(text.find(kClose, start), text.size());
        if (close - start > kLongQuoteBytes) return true;
    }
    return false;
}

} // namespace

bool has_personal_mark(std::string_view text) {
    const std::string folded = portus::web::js::to_lower_case(portus::web::js::nfkc(text));
    return has_account_name(folded) || has_x_address(folded) || has_long_quote(folded);
}

} // namespace tendentia::analysis
