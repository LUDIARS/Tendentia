// Domain: trend-crawler
#pragma once
// 名前を付けて残すマップ。1 つのマップ = 名前 + 選んだジャンル。5 つまでを cookie 1 つに JSON
// で持つ
//   ログインは要らない。cookie の形は Node 版と同じ
#include "trend/types.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::screens {

inline constexpr std::string_view kPresetsCookie = "td_maps";
inline constexpr std::size_t kMaxPresets = 5;
inline constexpr std::size_t kMaxPresetName = 20;

struct MapPreset {
    std::string name;
    // nullopt なら全部 (あとで増えたジャンルも入る)。空なら 1 つも選んでいない
    std::optional<std::vector<trend::Genre>> genres;

    bool operator==(const MapPreset&) const = default;
};

struct MapPresets {
    std::size_t active = 0;
    std::vector<MapPreset> maps; // 1 つ以上

    bool operator==(const MapPresets&) const = default;
};

[[nodiscard]] MapPresets default_presets();
// 壊れていれば既定に戻す。知らないジャンルと、多すぎるマップは落とす
[[nodiscard]] MapPresets read_presets(std::string_view written);
[[nodiscard]] std::string presets_text(const MapPresets& presets);

// 選ばれているジャンル。画面の順
[[nodiscard]] std::vector<trend::Genre> selected_genres(const MapPreset& preset);

// 画面の操作 1 つ。知らない操作と、範囲の外の番号は、何も変えない
//   toggle / focus <ジャンル>、all、clear、open / remove <番号>、add、rename <名前>
//   (開いているマップ)
void change_presets(MapPresets& presets, std::string_view action, std::string_view value);

} // namespace tendentia::screens
