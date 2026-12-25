// Domain: trend-analysis
#include "morning/report_terms.h"

#include "morning/report_text.h"

#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

namespace tendentia::morning {
namespace {

namespace js = portus::web::js;

// 告知の決まり文句と書式の語。どの話題にも付くので、比べる語に入れない
constexpr auto kBoilerplate = std::to_array<std::string_view>(
    {"期間限定", "数量限定", "販売開始", "発売開始", "発売決定", "予約開始", "配信開始", "提供開始",
     "放送決定", "公開決定", "開催決定", "新商品",   "新発売",   "新登場",   "全国発売", "最新作",
     "日本初",   "初登場",   "新作発表", "今週",     "本日発売", "jst",      "the",      "and",
     "for",      "with",     "from",     "news",     "japan",    "web",      "times",    "digest"});

constexpr std::size_t kMinRun = 3;

bool is_kana(char32_t letter) {
    constexpr char32_t kFirst = U'ァ';
    constexpr char32_t kLast = U'ヺ';
    return (letter >= kFirst && letter <= kLast) || letter == U'ー';
}
bool is_kanji(char32_t letter) {
    constexpr char32_t kFirst = 0x4E00;
    constexpr char32_t kLast = 0x9FFF;
    return (letter >= kFirst && letter <= kLast) || letter == U'々';
}
bool is_latin_part(char32_t letter) {
    return is_latin(letter) || is_digit(letter) || letter == U'\'' || letter == U'’' ||
           letter == U'+' || letter == U'-';
}

void add_term(std::vector<std::string>& terms, std::u32string_view found) {
    std::string term = js_trim(js::to_lower_case(js::nfkc(utf8(found))));
    if (js_length(term) < 2 || std::ranges::contains(kBoilerplate, term) ||
        std::ranges::contains(terms, term) ||
        term.find_first_not_of("0123456789") == std::string::npos)
        return;
    terms.push_back(std::move(term));
}

// 『作品名』「言葉」。中は 2〜30 文字
void add_quoted(std::vector<std::string>& terms, std::u32string_view text) {
    constexpr std::size_t kShortest = 2;
    constexpr std::size_t kLongest = 30;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] != U'『' && text[at] != U'「') continue;
        const std::size_t end = text.find_first_of(U"』」", at + 1);
        if (end == std::u32string_view::npos) return;
        const std::size_t length = end - at - 1;
        if (length < kShortest || length > kLongest) continue;
        add_term(terms, text.substr(at + 1, length));
        at = end;
    }
}

// begins で始まり、continues が続く所
template <class Begins, class Continues>
void add_runs(std::vector<std::string>& terms, std::u32string_view text, Begins begins,
              Continues continues) {
    for (std::size_t at = 0; at < text.size();) {
        if (!begins(text[at])) {
            ++at;
            continue;
        }
        std::size_t end = at + 1;
        while (end < text.size() && continues(text[end])) ++end;
        if (end - at >= kMinRun) add_term(terms, text.substr(at, end - at));
        at = end;
    }
}

std::size_t spaces_at(std::u32string_view text, std::size_t at) {
    std::size_t end = at;
    while (end < text.size() && is_js_space(text[end])) ++end;
    return end - at;
}

// text の全体が、空白、区切り、空白、媒体名 (1〜40 文字) か
bool is_spaced_suffix(std::u32string_view text) {
    constexpr std::u32string_view kSeparators = U"-–—|·";
    constexpr std::size_t kLongestName = 40;
    const std::size_t separator = spaces_at(text, 0);
    if (separator == 0 || separator >= text.size() || !kSeparators.contains(text[separator]))
        return false;
    const std::u32string_view rest = text.substr(separator + 1);
    const std::size_t spaces = std::min(spaces_at(rest, 0), rest.empty() ? 0 : rest.size() - 1);
    return spaces > 0 && rest.size() - spaces <= kLongestName &&
           rest.find_first_of(kSeparators) == std::u32string_view::npos;
}

// 空白 (無くてもよい)、|、媒体名 (1〜40 文字)
bool is_barred_suffix(std::u32string_view text) {
    constexpr std::size_t kLongestName = 40;
    const std::size_t bar = spaces_at(text, 0);
    if (bar >= text.size() || text[bar] != U'|') return false;
    const std::u32string_view name = text.substr(bar + 1);
    return !name.empty() && name.size() <= kLongestName && !name.contains(U'|');
}

// 空白 (無くてもよい)、(媒体名 (1〜30 文字))
bool is_bracketed_suffix(std::u32string_view text) {
    constexpr std::size_t kLongestName = 30;
    const std::size_t open = spaces_at(text, 0);
    if (open >= text.size() || text[open] != U'(' || !text.ends_with(U')')) return false;
    const std::u32string_view inside = text.substr(open + 1);
    const std::size_t length = inside.empty() ? 0 : inside.size() - 1;
    return length >= 1 && length <= kLongestName &&
           inside.substr(0, length).find_first_of(U"()") == std::u32string_view::npos;
}

std::u32string_view without_suffix(std::u32string_view title) {
    for (std::size_t at = 0; at < title.size(); ++at) {
        const std::u32string_view rest = title.substr(at);
        if (is_spaced_suffix(rest) || is_barred_suffix(rest) || is_bracketed_suffix(rest))
            return title.substr(0, at);
    }
    return title;
}

} // namespace

std::string strip_site_suffix(std::string_view title) {
    constexpr int kMaxRounds = 3;
    constexpr std::size_t kShortestTitle = 8;
    std::string current(title);
    for (int round = 0; round < kMaxRounds; ++round) {
        std::string next = utf8(without_suffix(code_points(current)));
        if (next == current || js_length(next) < kShortestTitle) break;
        current = std::move(next);
    }
    return current;
}

Terms extract_terms(std::string_view topic, std::string_view attention) {
    const std::u32string title = code_points(strip_site_suffix(js::nfkc(topic)));
    Terms terms;
    add_quoted(terms.strong, title);
    add_quoted(terms.strong, code_points(js::nfkc(attention)));
    add_runs(terms.weak, title, is_kana, is_kana);
    add_runs(terms.weak, title, is_latin, is_latin_part);
    add_runs(terms.weak, title, is_kanji, is_kanji);
    std::erase_if(terms.weak, [&terms](const std::string& term) {
        return std::ranges::contains(terms.strong, term);
    });
    return terms;
}

} // namespace tendentia::morning
