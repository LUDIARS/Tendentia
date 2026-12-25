// Domain: trend-analysis
#include "morning/report_text.h"

#include <portus/web/text/text.hpp>
#include <portus/web/text/utf8.hpp>

namespace tendentia::morning {
namespace {

namespace js = portus::web::js;

constexpr char32_t kLastBmp = 0xFFFF; // これより大きい文字は、UTF-16 で 2 単位になる

} // namespace

std::u32string code_points(std::string_view text) {
    std::u32string letters;
    letters.reserve(text.size());
    for (std::size_t at = 0; at < text.size();) {
        const js::DecodedChar next = js::char_at(text, at);
        letters += next.code_point;
        at += next.bytes;
    }
    return letters;
}

std::string utf8(std::u32string_view text) {
    std::string bytes;
    bytes.reserve(text.size());
    for (const char32_t letter : text) js::append_utf8(bytes, letter);
    return bytes;
}

std::size_t js_length(std::string_view text) {
    std::size_t units = 0;
    for (const char32_t letter : code_points(text)) units += letter > kLastBmp ? 2 : 1;
    return units;
}

bool is_js_space(char32_t code_point) {
    std::string bytes;
    js::append_utf8(bytes, code_point);
    return js::whitespace_at(bytes, 0) != 0;
}

std::string js_trim(std::string_view text) {
    const std::u32string letters = code_points(text);
    std::size_t first = 0;
    std::size_t last = letters.size();
    while (first < last && is_js_space(letters[first])) ++first;
    while (last > first && is_js_space(letters[last - 1])) --last;
    return utf8(std::u32string_view(letters).substr(first, last - first));
}

std::string clipped(std::string_view text, std::size_t units) {
    if (js_length(text) <= units) return std::string(text);
    return js::slice_units(text, units - 1) + "…";
}

std::string joined(const std::vector<std::string>& words, std::string_view separator) {
    std::string text;
    for (const std::string& word : words) {
        if (&word != words.data()) text += separator;
        text += word;
    }
    return text;
}

} // namespace tendentia::morning
