// Domain: trend-crawler
#include "screens/map_presets.h"

#include <portus/json.hpp>
#include <portus/text.hpp>
#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <charconv>
#include <system_error>
#include <utility>

namespace tendentia::screens {
namespace {

using portus::Json;
using trend::Genre;

// 長さは、Node 版と同じく UTF-16 で数える
std::string shortened(std::string_view text) {
    std::size_t at = 0;
    std::size_t length = 0;
    while (at < text.size()) {
        const auto [letter, bytes] = portus::web::js::char_at(text, at);
        length += letter > 0xFFFF ? 2 : 1;
        if (length > kMaxPresetName) break;
        at += bytes;
    }
    return std::string(text.substr(0, at));
}

std::string clean_name(std::string_view written, std::string fallback) {
    std::string name = shortened(portus::ecma_trim(written));
    return name.empty() ? std::move(fallback) : name;
}

std::string numbered_name(std::size_t number) { return "マップ " + std::to_string(number); }

std::optional<std::vector<Genre>> read_genres(const Json& written) {
    if (!written.is_array()) return std::nullopt;
    std::vector<Genre> genres;
    for (const Json& id : written.items()) {
        const std::optional<Genre> genre = trend::genre_from_id(id.as_string());
        if (genre && !std::ranges::contains(genres, *genre)) genres.push_back(*genre);
    }
    return genres;
}

std::optional<std::size_t> index_from(std::string_view text, std::size_t count) {
    std::size_t index = 0;
    const char* const end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, index);
    if (error != std::errc() || stopped != end || index >= count) return std::nullopt;
    return index;
}

void toggle(MapPreset& preset, Genre genre) {
    const std::vector<Genre> selected = selected_genres(preset);
    std::vector<Genre> next;
    for (const Genre each : trend::all_genres()) {
        const bool was_selected = std::ranges::contains(selected, each);
        if (was_selected != (each == genre)) next.push_back(each);
    }
    if (next.size() == trend::kGenreCount) {
        preset.genres.reset();
    } else {
        preset.genres = std::move(next);
    }
}

void add(MapPresets& presets) {
    if (presets.maps.size() >= kMaxPresets) return;
    std::size_t number = presets.maps.size() + 1;
    while (std::ranges::contains(presets.maps, numbered_name(number), &MapPreset::name)) ++number;
    presets.maps.push_back({.name = numbered_name(number), .genres = std::nullopt});
    presets.active = presets.maps.size() - 1;
}

// 最後の 1 つは消さない
void remove(MapPresets& presets, std::size_t index) {
    if (presets.maps.size() <= 1) return;
    presets.maps.erase(presets.maps.begin() + static_cast<std::ptrdiff_t>(index));
    if (presets.active > 0 && (presets.active > index || presets.active >= presets.maps.size()))
        --presets.active;
}

} // namespace

MapPresets default_presets() {
    return {.active = 0, .maps = {{.name = numbered_name(1), .genres = std::nullopt}}};
}

MapPresets read_presets(std::string_view written) {
    Json stored;
    try {
        stored = Json::parse(written);
    } catch (const portus::JsonError&) { // 壊れた cookie で画面を止めない
        return default_presets();
    }
    const Json& maps = stored.at("maps");
    if (!maps.is_array() || maps.items().empty()) return default_presets();
    MapPresets presets;
    for (const Json& map : maps.items()) {
        if (presets.maps.size() == kMaxPresets) break;
        presets.maps.push_back(
            {.name = clean_name(map.at("name").as_string(), numbered_name(presets.maps.size() + 1)),
             .genres = read_genres(map.at("genres"))});
    }
    const double active = stored.at("active").as_number();
    for (std::size_t index = 0; index < presets.maps.size(); ++index)
        if (active == static_cast<double>(index)) presets.active = index;
    return presets;
}

std::string presets_text(const MapPresets& presets) {
    Json::Array maps;
    for (const MapPreset& preset : presets.maps) {
        Json genres("all");
        if (preset.genres) {
            Json::Array ids;
            for (const Genre genre : *preset.genres) ids.emplace_back(trend::genre_id(genre));
            genres = Json(std::move(ids));
        }
        maps.push_back(Json::object({{"name", preset.name}, {"genres", std::move(genres)}}));
    }
    return Json::object(
               {{"active", static_cast<std::int64_t>(presets.active)}, {"maps", std::move(maps)}})
        .dump();
}

std::vector<Genre> selected_genres(const MapPreset& preset) {
    std::vector<Genre> selected;
    for (const Genre genre : trend::all_genres())
        if (!preset.genres || std::ranges::contains(*preset.genres, genre))
            selected.push_back(genre);
    return selected;
}

void change_presets(MapPresets& presets, std::string_view action, std::string_view value) {
    MapPreset& active = presets.maps.at(presets.active);
    const std::optional<Genre> genre = trend::genre_from_id(value);
    const std::optional<std::size_t> index = index_from(value, presets.maps.size());
    if (action == "toggle" && genre) {
        toggle(active, *genre);
    } else if (action == "focus" && genre) { // もうそのジャンルだけなら、全部に戻す
        const std::vector<Genre> only{*genre};
        active.genres = active.genres == only ? std::nullopt : std::optional(only);
    } else if (action == "all") {
        active.genres.reset();
    } else if (action == "clear") {
        active.genres.emplace();
    } else if (action == "open" && index) {
        presets.active = *index;
    } else if (action == "remove" && index) {
        remove(presets, *index);
    } else if (action == "add") {
        add(presets);
    } else if (action == "rename") {
        active.name = clean_name(value, active.name);
    }
}

} // namespace tendentia::screens
