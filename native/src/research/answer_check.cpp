// Domain: trend-analysis
#include "research/answer_check.h"

#include "analysis/private_text.h"
#include "support/utc_time.h"
#include "trend/types.h"

#include <portus/text.hpp>
#include <portus/web/net/web_url.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace tendentia::research {
namespace {

using grok::Job;
using portus::Json;
using Names = std::vector<std::string_view>;

constexpr std::size_t kWordUnits = 60;
constexpr std::size_t kSentenceUnits = 300;

enum class Kind : std::uint8_t {
    Word,         // 話題の言葉など、短いもの
    Sentence,     // 1 文
    OptionalText, // 無くてもよい (null か空)
    OneOf,
    Address, // X 以外の公開の URL
    Moment,  // 日時か日付
    Words,   // 短い言葉の並び
};

struct FieldView {
    std::string_view name;
    Kind kind = Kind::Word;
    Names choices{}; // OneOf だけ
};

struct ShapeView {
    std::string_view list;
    std::vector<FieldView> fields;
    // この欄がこの値の行だけは、URL が無くてよい。欄の名前が空なら、いつも要る
    std::string_view no_address_field{};
    std::string_view no_address_value{};
    std::size_t max_rows = 60;
};

Names genres() {
    const std::span<const std::string_view> ids = trend::genre_ids();
    return {ids.begin(), ids.end()};
}

Names groups() {
    return {"age_10s", "age_20s", "age_30s", "age_40s",   "age_50s", "age_60s",
            "age_70s", "student", "worker",  "homemaker", "creator", "gamer"};
}

ShapeView shape_of(Job job) {
    using enum Kind;
    switch (job) {
        case Job::Daily:
            return {.list = "items",
                    .fields = {{"genre", OneOf, genres()},
                               {"topic", Word},
                               {"attention", Sentence},
                               {"seen_on", OneOf, {"x", "web", "both"}},
                               {"url", Address},
                               {"published_at", Moment}}};
        case Job::AudienceDaily:
            return {
                .list = "items",
                .fields = {{"audience",
                            OneOf,
                            {"age_10s", "age_20s", "age_30s", "age_40s", "age_50s", "age_60plus",
                             "student", "worker", "homemaker", "creator", "gamer"}},
                           {"topic", Word},
                           {"why_this_audience", Sentence},
                           {"basis", OneOf, {"x_tendency", "article", "official"}},
                           {"url", Address}},
                .no_address_field = "basis",
                .no_address_value = "x_tendency"};
        case Job::Calendar:
            return {.list = "items",
                    .fields = {{"title", Word},
                               {"kind",
                                OneOf,
                                {"broadcast", "release", "match", "announcement", "award",
                                 "anniversary", "event"}},
                               {"genre", OneOf, genres()},
                               {"starts_at", Moment},
                               {"keywords", Words},
                               {"url", Address}}};
        case Job::ProfileWords:
            return {.list = "profile_words",
                    .fields = {{"group", OneOf, groups()},
                               {"words", Words},
                               {"confusing", Words},
                               {"note", OptionalText}}};
        case Job::CauseSamples:
            return {
                .list = "trend_causes",
                .fields = {
                    {"topic", Word},
                    {"category",
                     OneOf,
                     {"芸能", "アニメ", "ゲーム", "スポーツ", "食べ物", "テレビ", "天気", "IT"}},
                    {"started_at", Moment},
                    {"trigger",
                     OneOf,
                     {"放送", "発売", "発表", "試合", "受賞", "事故", "記念日", "投稿の広がり"}},
                    {"cause", Sentence},
                    {"background", OptionalText},
                    {"url", Address},
                    {"published_at", Moment}}};
        case Job::Context:
            return {.list = "findings",
                    .fields = {{"kind", OneOf, {"trigger", "background", "reaction"}},
                               {"claim", Sentence},
                               {"where", OneOf, {"web", "x"}},
                               {"url", Address},
                               {"at", Moment}},
                    .no_address_field = "where",
                    .no_address_value = "x",
                    .max_rows = 12};
        case Job::Population:
            return {.list = "sources",
                    .fields = {{"scope", Sentence},
                               {"measure", Sentence},
                               {"value", Word},
                               {"unit", Word},
                               {"group", Word},
                               {"region", Word},
                               {"sample_size", OptionalText},
                               {"period", OptionalText},
                               {"publisher", Word},
                               {"url", Address}},
                    .max_rows = 10};
        case Job::MissReview:
            return {.list = "events",
                    .fields = {{"event", Sentence},
                               {"effect", OneOf, {"longer", "shorter", "bigger", "smaller"}},
                               {"known_before", OneOf, {"yes", "no", "unknown"}},
                               {"url", Address},
                               {"at", Moment}},
                    .max_rows = 5};
    }
    return {};
}

// 使えなければ nullopt
std::optional<std::string> clean_text(const Json& written, std::size_t max_units) {
    const std::string text(portus::ecma_trim(written.as_string()));
    const bool has_control =
        std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) < ' '; });
    if (text.empty() || has_control || portus::utf16_length(text) > max_units ||
        analysis::has_personal_mark(text))
        return std::nullopt;
    return text;
}

bool is_public_address(const std::string& text) {
    const auto url = portus::web::net::parse_web_url(text);
    return url && (url->protocol == "https:" || url->protocol == "http:") &&
           !analysis::has_personal_mark(text);
}

std::optional<Json> clean_words(const Json& written) {
    constexpr std::size_t kMaxWords = 40;
    if (!written.is_array() || written.items().size() > kMaxWords) return std::nullopt;
    Json words = Json::array();
    for (const Json& word : written.items())
        if (std::optional<std::string> text = clean_text(word, kWordUnits))
            words.push_back(*std::move(text));
    return words;
}

std::optional<Json> clean_value(const FieldView& field, const Json& written) {
    const auto text_or_none = [&](std::size_t max_units) -> std::optional<Json> {
        std::optional<std::string> text = clean_text(written, max_units);
        return text ? std::optional<Json>(*std::move(text)) : std::nullopt;
    };
    switch (field.kind) {
        case Kind::Word: return text_or_none(kWordUnits);
        case Kind::Sentence: return text_or_none(kSentenceUnits);
        case Kind::OptionalText:
            if (written.is_null() || (written.is_string() && written.as_string().empty()))
                return Json("");
            if (written.is_number()) return Json(written.dump());
            return text_or_none(kSentenceUnits);
        case Kind::OneOf:
            return std::ranges::contains(field.choices, written.as_string())
                       ? std::optional(written)
                       : std::nullopt;
        case Kind::Address:
            return is_public_address(written.as_string()) ? std::optional(written) : std::nullopt;
        case Kind::Moment:
            return support::time_from_iso(written.as_string()) ? std::optional(written)
                                                               : std::nullopt;
        case Kind::Words: return clean_words(written);
    }
    return std::nullopt;
}

std::optional<Json> clean_row(const ShapeView& shape, const Json& written) {
    if (!written.is_object()) return std::nullopt;
    const bool can_omit_address =
        !shape.no_address_field.empty() &&
        written.at(shape.no_address_field).as_string() == shape.no_address_value;
    Json row = Json::object({});
    for (const FieldView& field : shape.fields) {
        const Json& value = written.at(field.name);
        if (field.kind == Kind::Address && can_omit_address) {
            if (!value.is_null()) return std::nullopt; // X で見たと言いながら、URL がある
            continue;
        }
        std::optional<Json> clean = clean_value(field, value);
        if (!clean) return std::nullopt;
        row.set(std::string(field.name), *std::move(clean));
    }
    return row;
}

} // namespace

support::Expected<CheckedAnswer> check_answer(Job job, const Json& answer) {
    const ShapeView shape = shape_of(job);
    const Json& list = answer.at(shape.list);
    if (!list.is_array()) return support::failure("答えの形が決めたものと違います");
    CheckedAnswer checked;
    for (const Json& written : list.items()) {
        std::optional<Json> row =
            checked.rows.size() < shape.max_rows ? clean_row(shape, written) : std::nullopt;
        if (row) {
            checked.rows.push_back(*std::move(row));
        } else {
            ++checked.dropped;
        }
    }
    return checked;
}

} // namespace tendentia::research
