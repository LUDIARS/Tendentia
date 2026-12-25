// Domain: trend-analysis
#include "x_sample/profile_words.h"

#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>

#include <algorithm>
#include <charconv>
#include <set>
#include <span>
#include <string>

namespace tendentia::x_sample {
namespace {

using audience::AgeBand;
using Words = std::span<const std::string_view>;

constexpr std::array<std::string_view, 14> kTeenWords{"高校生", "中学生", "中高生", "高1", "高2",
                                                      "高3",    "中1",    "中2",    "中3", "jk",
                                                      "dk",     "fjk",    "sjk",    "ljk"};
constexpr std::array<std::string_view, 21> kStudentWords{
    "高校生", "中学生", "中高生", "大学生", "院生", "専門学生", "専門学校生",
    "学生",   "高1",    "高2",    "高3",    "中1",  "中2",      "中3",
    "jk",     "dk",     "fjk",    "sjk",    "ljk",  "大学1年",  "大学2年"};
constexpr std::array<std::string_view, 6> kWorkerWords{"会社員",   "社会人", "サラリーマン",
                                                       "会社勤め", "公務員", "ol"};
constexpr std::array<std::string_view, 8> kHomemakerWords{"主婦",   "主夫",   "子育て", "育児",
                                                          "児の母", "児の父", "児ママ", "児パパ"};
constexpr std::array<std::string_view, 10> kCreatorWords{
    "イラストレーター", "絵描き", "絵師",         "漫画家", "作曲家",
    "ボカロp",          "字書き", "クリエイター", "小説家", "デザイナー"};
constexpr std::array<std::string_view, 6> kGamerWords{"ゲーマー",   "ゲーム好き",   "ゲーム実況",
                                                      "ゲーム配信", "ゲームが好き", "ゲーム垢"};

// 本人のことではなくなる書き方
constexpr std::array<std::string_view, 9> kBefore{"元",       "非",   "永遠の", "心は", "対象は",
                                                  "精神年齢", "推定", "~",      "〜"};
constexpr std::array<std::string_view, 16> kRightAfter{
    "以上", "以下", "未満", "向け", "まで", "限定", "募集", "お断り",
    "時代", "↑",    "↓",    "+",    "~",    "〜",   "-",    "の方"};
constexpr std::array<std::string_view, 16> kFamily{"の娘", "の息子", "の子", "の母", "の父", "の親",
                                                   "の妻", "の夫",   "の嫁", "の兄", "の姉", "の弟",
                                                   "の妹", "の孫",   "ママ", "パパ"};
constexpr std::array<std::string_view, 12> kSeparators{" ",  "\n", "\t", "/", "|", "、",
                                                       "。", "・", ",",  "◆", "★", "("};

bool is_ascii_word(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

class ProfileText {
public:
    explicit ProfileText(std::string_view profile)
        : text_(portus::web::js::to_lower_case(portus::web::js::nfkc(profile))) {}

    // words のどれかを、本人のこととして書いているか
    [[nodiscard]] bool says(Words words, bool can_be_family) const {
        return std::ranges::any_of(words, [&](std::string_view word) {
            for (std::size_t at = text_.find(word); at != std::string::npos;
                 at = text_.find(word, at + 1))
                if (is_whole(at, word) && is_own(at, at + word.size(), can_be_family)) return true;
            return false;
        });
    }

    void add_written_ages(std::set<AgeBand>& ages, int year) const {
        for (std::size_t at = 0; at < text_.size();) {
            const auto end = std::find_if_not(text_.begin() + static_cast<std::ptrdiff_t>(at),
                                              text_.end(), is_digit);
            const auto length = static_cast<std::size_t>(end - text_.begin()) - at;
            if (length > 0) add_number(ages, at, length, year);
            at += std::max<std::size_t>(length, 1);
        }
    }

private:
    [[nodiscard]] std::string_view after(std::size_t at) const {
        return std::string_view(text_).substr(at);
    }

    // 英字の言葉は語の途中と、数字で終わる言葉は数字の途中と合わせない
    [[nodiscard]] bool is_whole(std::size_t at, std::string_view word) const {
        const std::string_view rest = after(at + word.size());
        if (is_digit(word.back()) && !rest.empty() && is_digit(rest.front())) return false;
        if (!is_ascii_word(word.front())) return true;
        return (at == 0 || !is_ascii_word(text_.at(at - 1))) &&
               (rest.empty() || !is_ascii_word(rest.front()));
    }

    [[nodiscard]] bool is_own(std::size_t start, std::size_t end, bool can_be_family) const {
        const std::string_view before = std::string_view(text_).substr(0, start);
        const std::string_view rest = after(end);
        std::size_t stop = rest.size();
        for (const std::string_view separator : kSeparators)
            stop = std::min(stop, rest.find(separator));
        const std::string_view phrase = rest.substr(0, stop);
        return std::ranges::none_of(kBefore, [&](auto word) { return before.ends_with(word); }) &&
               std::ranges::none_of(kRightAfter,
                                    [&](auto word) { return phrase.starts_with(word); }) &&
               (can_be_family ||
                std::ranges::none_of(kFamily, [&](auto word) { return phrase.contains(word); }));
    }

    void add_number(std::set<AgeBand>& ages, std::size_t at, std::size_t length, int year) const {
        constexpr std::size_t kLongest = 4;
        constexpr int kOldestBirth = 1900;
        if (length > kLongest) return;
        int number = 0;
        std::from_chars(text_.data() + at, text_.data() + at + length, number);
        const std::string_view rest = after(at + length);
        std::string_view unit;
        int age = 0;
        for (const std::string_view word : {"年生まれ", "生まれ", "代", "歳", "才"}) {
            if (!rest.starts_with(word)) continue;
            unit = word;
            const bool is_birth = word.ends_with("生まれ");
            if (is_birth && number < kOldestBirth) return;
            if (word == "代" && number % 10 != 0) return;
            age = is_birth ? year - number : number;
            break;
        }
        const std::optional<AgeBand> band = band_of(age, unit == "代");
        if (band && is_own(at, at + length + unit.size(), false)) ages.insert(*band);
    }

    static std::optional<AgeBand> band_of(int age, bool is_decade) {
        constexpr int kYoungest = 13;
        constexpr int kOldest = 79;
        if (age < (is_decade ? 10 : kYoungest) || age > kOldest) return std::nullopt;
        return static_cast<AgeBand>(age / 10 - 1);
    }

    std::string text_;
};

struct GroupWordsView {
    Group group;
    std::string_view label;
    Words words;
    bool can_be_family; // 「2 児の母」のように、家族の言葉が本人のことを指す
};
constexpr std::array<GroupWordsView, kGroupCount> kGroups{{
    {Group::Student, "学生", kStudentWords, false},
    {Group::Worker, "会社や役所で働く人", kWorkerWords, false},
    {Group::Homemaker, "家事や子育てが中心の人", kHomemakerWords, true},
    {Group::Creator, "絵や音楽や文章を作る人", kCreatorWords, false},
    {Group::Gamer, "ゲームをする人", kGamerWords, false},
}};

} // namespace

const std::array<Group, kGroupCount>& all_groups() {
    static constexpr std::array<Group, kGroupCount> kAll{
        Group::Student, Group::Worker, Group::Homemaker, Group::Creator, Group::Gamer};
    return kAll;
}

std::string_view group_label(Group group) {
    return std::ranges::find(kGroups, group, &GroupWordsView::group)->label;
}

Declared read_profile(std::string_view profile, int year) {
    const ProfileText text(profile);
    Declared declared;
    std::set<AgeBand> ages;
    text.add_written_ages(ages, year);
    if (text.says(kTeenWords, false)) ages.insert(AgeBand::Teens);
    if (ages.size() == 1) declared.age = *ages.begin();
    for (const GroupWordsView& one : kGroups)
        declared.groups.set(static_cast<std::size_t>(one.group),
                            text.says(one.words, one.can_be_family));
    return declared;
}

} // namespace tendentia::x_sample
