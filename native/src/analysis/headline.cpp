// Domain: trend-analysis
#include "analysis/headline.h"

#include "trend/trend_key.h"

#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>
#include <portus/web/text/text.hpp>
#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace tendentia::analysis {
namespace {

namespace js = portus::web::js;

enum class Script : std::uint8_t { Other, Kanji, Katakana, Letter, Digit };

struct ScriptRangeView {
    char32_t first;
    char32_t last;
    Script script;
};
constexpr std::array kScripts{
    ScriptRangeView{U'0', U'9', Script::Digit},
    ScriptRangeView{U'A', U'Z', Script::Letter},
    ScriptRangeView{U'a', U'z', Script::Letter},
    ScriptRangeView{U'\u00C0', U'\u024F', Script::Letter},
    ScriptRangeView{U'\u3005', U'\u3006', Script::Kanji}, // 々 〆
    ScriptRangeView{U'\u30A1', U'\u30FA', Script::Katakana},
    ScriptRangeView{U'\u30FC', U'\u30FE', Script::Katakana}, // ー ヽ ヾ
    ScriptRangeView{U'\u3400', U'\u4DBF', Script::Kanji},
    ScriptRangeView{U'\u4E00', U'\u9FFF', Script::Kanji},
};

Script script_of(char32_t code_point) {
    const auto found = std::ranges::find_if(kScripts, [&](const ScriptRangeView& range) {
        return range.first <= code_point && code_point <= range.last;
    });
    return found == kScripts.end() ? Script::Other : found->script;
}

struct Run {
    std::string text;
    std::size_t length = 0; // 字の数
    bool is_only_kanji = true;
    bool has_letter = false; // 数字のほかの字があるか
    bool starts_with_digit = false;
};

// 見出しの言葉として毎日のように出るもの。話題の名前にしない
constexpr std::array<std::string_view, 58> kEverydayWords{
    "発売",         "発表",   "開始",     "公開",     "登場",       "新商品",   "新製品",
    "話題",         "人気",   "最新",     "限定",     "今日",       "明日",     "昨日",
    "今年",         "来年",   "日本",     "東京",     "世界",       "女性",     "男性",
    "理由",         "方法",   "無料",     "アプリ",   "ニュース",   "トレンド", "株価",
    "企業",         "会社",   "社長",     "市場",     "ランキング", "サービス", "イベント",
    "キャンペーン", "コラボ", "オープン", "期間限定", "数量限定",   "全国",     "海外",
    "国内",         "政府",   "首相",     "開催",     "決定",       "予定",     "可能",
    "必要",         "問題",   "影響",     "対応",     "情報",       "動画",     "写真",
    "商品",         "新作"};
constexpr std::array<std::string_view, 60> kEverydayEnglish{
    "the",  "and",  "for",  "new",  "with", "from",   "how",   "why",   "what",  "you",
    "your", "are",  "this", "that", "has",  "have",   "its",   "not",   "after", "will",
    "into", "all",  "can",  "out",  "who",  "more",   "about", "first", "says",  "now",
    "was",  "were", "but",  "his",  "her",  "they",   "their", "our",   "one",   "two",
    "just", "over", "than", "when", "top",  "best",   "get",   "news",  "video", "live",
    "day",  "year", "week", "time", "make", "people", "world", "show",  "today", "www"};

bool is_everyday(std::string_view key) {
    return std::ranges::contains(kEverydayWords, key) ||
           std::ranges::contains(kEverydayEnglish, key);
}

bool can_name_topic(const Run& run) {
    constexpr std::size_t kMinKanji = 2;
    constexpr std::size_t kMinMixed = 3;
    if (run.starts_with_digit || !run.has_letter) return false;
    return run.length >= (run.is_only_kanji ? kMinKanji : kMinMixed);
}

std::vector<Run> runs_in(std::string_view text) {
    std::vector<Run> runs;
    bool is_open = false;
    for (std::size_t at = 0; at < text.size();) {
        const js::DecodedChar next = js::char_at(text, at);
        const Script script = script_of(next.code_point);
        if (script == Script::Other) {
            is_open = false;
        } else {
            if (!is_open)
                runs.push_back({.text = {}, .starts_with_digit = script == Script::Digit});
            is_open = true;
            Run& run = runs.back();
            run.text.append(text, at, next.bytes);
            ++run.length;
            run.is_only_kanji = run.is_only_kanji && script == Script::Kanji;
            run.has_letter = run.has_letter || script != Script::Digit;
        }
        at += next.bytes;
    }
    return runs;
}

bool is_ascii(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

std::size_t length_of(std::string_view text) {
    std::size_t length = 0;
    for (std::size_t at = 0; at < text.size(); at += js::char_at(text, at).bytes) ++length;
    return length;
}

} // namespace

Headline split_publisher(std::string_view title) {
    constexpr std::array<std::string_view, 5> kMarks{" - ", " | ", "｜", " – ", " — "};
    std::size_t cut = std::string_view::npos;
    std::size_t after = 0;
    for (const std::string_view mark : kMarks) {
        const std::size_t found = title.rfind(mark);
        if (found == std::string_view::npos || found == 0) continue;
        if (cut != std::string_view::npos && found < cut) continue;
        cut = found;
        after = found + mark.size();
    }
    if (cut == std::string_view::npos || after >= title.size())
        return {.text = std::string(title), .publisher = std::nullopt};
    return {.text = std::string(title.substr(0, cut)),
            .publisher = std::string(title.substr(after))};
}

std::vector<Term> terms_in(std::string_view headline) {
    std::vector<Term> terms;
    for (Run& run : runs_in(js::nfkc(headline))) {
        if (!can_name_topic(run)) continue;
        std::string key = trend::trend_key(run.text);
        if (key.empty() || is_everyday(key)) continue;
        terms.push_back({.text = std::move(run.text), .key = std::move(key)});
    }
    return terms;
}

TopicName::TopicName(std::string key) : key_(std::move(key)) {
    constexpr std::size_t kMinLength = 3;
    constexpr std::size_t kMinKanji = 2;
    const std::vector<Run> runs = runs_in(key_);
    const std::size_t length = length_of(key_);
    const bool is_kanji = runs.size() == 1 && runs[0].is_only_kanji && runs[0].length == length;
    if (length < (is_kanji ? kMinKanji : kMinLength)) return;
    match_ = is_ascii(key_) ? Match::Words : Match::Part;
}

HeadlineText::HeadlineText(std::string_view headline) : key_(trend::trend_key(headline)) {
    constexpr std::size_t kMaxWords = 5; // これより多い語でできた名前は、つながない
    const std::string folded = js::to_lower_case(js::nfkc(headline));
    std::vector<std::string> words;
    std::string word;
    const auto close_word = [&] {
        if (!word.empty()) words.push_back(std::exchange(word, {}));
    };
    for (const char c : folded) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            word += c;
        } else {
            close_word();
        }
    }
    close_word();
    for (std::size_t first = 0; first < words.size(); ++first) {
        std::string phrase;
        for (std::size_t at = first; at < std::min(words.size(), first + kMaxWords); ++at) {
            phrase += words[at];
            phrases_.insert(phrase);
        }
    }
}

bool HeadlineText::has(const TopicName& name) const {
    switch (name.match_) {
        case TopicName::Match::Whole: return !name.key_.empty() && name.key_ == key_;
        case TopicName::Match::Words: return phrases_.contains(name.key_);
        case TopicName::Match::Part: return key_.contains(name.key_);
    }
    return false;
}

} // namespace tendentia::analysis
