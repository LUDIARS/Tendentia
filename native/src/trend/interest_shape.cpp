// Domain: trend-crawler
#include "trend/interest_shape.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <utility>

namespace tendentia::trend {
namespace {

using portus::Json;
using portus::web::js::ShapeChecker;
using portus::web::js::Spot;

constexpr std::size_t kMaxKeywords = 50;
constexpr std::size_t kMaxKeywordLength = 40;
constexpr double kMaxWeight = 3;

std::string_view received_type(const Json& value) {
    if (value.is_null()) return "null";
    if (value.is_array()) return "array";
    if (value.is_string()) return "string";
    if (value.is_bool()) return "boolean";
    return "number";
}

void refuse_unknown_genres(const std::vector<std::string>& names, const Spot& at,
                           ShapeChecker& check) {
    Json keys = Json::array();
    std::string shown;
    for (const std::string& name : names) {
        shown += (shown.empty() ? "" : ", ") + Json(name).dump();
        keys.push_back(name);
    }
    check.add({{"code", "unrecognized_keys"}, {"keys", std::move(keys)}}, at,
              std::string(names.size() > 1 ? "Unrecognized keys: " : "Unrecognized key: ") + shown);
}

std::vector<std::pair<Genre, double>> read_weights(const Spot& at, ShapeChecker& check) {
    std::vector<std::pair<Genre, double>> weights;
    if (at.value() == nullptr) return weights;
    if (!at.value()->is_object()) {
        check.add(
            {{"expected", "record"}, {"code", "invalid_type"}}, at,
            "Invalid input: expected record, received " + std::string(received_type(*at.value())));
        return weights;
    }
    std::vector<std::string> unknown;
    for (const auto& [name, value] : at.value()->members()) {
        const std::optional<Genre> genre = genre_from_id(name);
        if (!genre) {
            unknown.push_back(name);
            continue;
        }
        weights.emplace_back(
            *genre, check.number(at.key(name), {.min = 0.0, .max = kMaxWeight}).as_number());
    }
    if (!unknown.empty()) refuse_unknown_genres(unknown, at, check);
    return weights;
}

std::vector<std::string> read_keywords(const Spot& at, ShapeChecker& check) {
    std::vector<std::string> keywords;
    if (at.value() == nullptr || !check.array(at)) return keywords;
    const std::size_t count = at.value()->items().size();
    if (count > kMaxKeywords) {
        check.add({{"origin", "array"},
                   {"code", "too_big"},
                   {"maximum", kMaxKeywords},
                   {"inclusive", true}},
                  at,
                  "Too big: expected array to have <=" + std::to_string(kMaxKeywords) + " items");
        return keywords;
    }
    for (std::size_t i = 0; i < count; ++i) {
        keywords.push_back(
            check.text(at.item(i), {.min = 1, .max = kMaxKeywordLength, .is_trimmed = true})
                .as_string());
    }
    return keywords;
}

} // namespace

std::optional<InterestPrefs> read_interest_prefs(const Json& written, ShapeChecker& check) {
    const Spot root(written);
    if (!check.object(root)) return std::nullopt;
    InterestPrefs prefs;
    prefs.genre_weights = read_weights(root.key("genreWeights"), check);
    prefs.keywords = read_keywords(root.key("keywords"), check);
    if (!check.passed()) return std::nullopt;
    return prefs;
}

std::optional<ClickInput> read_click_input(const Json& written, ShapeChecker& check) {
    constexpr std::size_t kMaxKeyLength = 200;
    constexpr std::size_t kMaxSourceIdLength = 80;
    constexpr std::size_t kMaxTitleLength = 1'000;
    const Spot root(written);
    if (!check.object(root)) return std::nullopt;
    ClickInput click;
    click.key = check.text(root.key("key"), {.min = 1, .max = kMaxKeyLength}).as_string();
    click.genre = genre_from_id(check.choice(root.key("genre"), genre_ids()).as_string())
                      .value_or(Genre::General);
    click.source_id =
        check.text(root.key("sourceId"), {.min = 1, .max = kMaxSourceIdLength}).as_string();
    if (const Spot title = root.key("title"); title.value() != nullptr)
        click.title = check.text(title, {.max = kMaxTitleLength}).as_string();
    if (!check.passed()) return std::nullopt;
    return click;
}

Json to_json(const InterestPrefs& prefs) {
    Json weights = Json::object();
    for (const auto& [genre, weight] : prefs.genre_weights)
        weights.set(std::string(genre_id(genre)), weight);
    Json keywords = Json::array();
    for (const std::string& keyword : prefs.keywords) keywords.push_back(keyword);
    return Json::object({{"genreWeights", std::move(weights)}, {"keywords", std::move(keywords)}});
}

InterestPrefs without_repeated_keywords(const InterestPrefs& prefs) {
    InterestPrefs unique{.genre_weights = prefs.genre_weights, .keywords = {}};
    for (const std::string& keyword : prefs.keywords) {
        if (!std::ranges::contains(unique.keywords, keyword)) unique.keywords.push_back(keyword);
    }
    return unique;
}

} // namespace tendentia::trend
