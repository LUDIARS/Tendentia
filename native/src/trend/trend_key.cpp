// Domain: trend-crawler
#include "trend/trend_key.h"

#include "trend/symbol_table.h"

#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>
#include <portus/web/text/text.hpp>
#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace tendentia::trend {
namespace {

namespace js = portus::web::js;

constexpr std::size_t kMaxKeyUnits = 200;

bool is_symbol(char32_t code_point) {
    const std::span<const CodePointRange> ranges = symbol_ranges();
    const auto after = std::ranges::upper_bound(ranges, code_point, {}, &CodePointRange::first);
    return after != ranges.begin() && code_point <= std::prev(after)->last;
}

} // namespace

std::string trend_key(std::string_view title) {
    const std::string folded = js::to_lower_case(js::nfkc(title));
    std::string key;
    key.reserve(folded.size());
    for (std::size_t at = 0; at < folded.size();) {
        const js::DecodedChar next = js::char_at(folded, at);
        if (js::whitespace_at(folded, at) == 0 && !is_symbol(next.code_point))
            key.append(folded, at, next.bytes);
        at += next.bytes;
    }
    return js::slice_units(key, kMaxKeyUnits);
}

} // namespace tendentia::trend
