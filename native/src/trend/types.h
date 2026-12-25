// Domain: trend-crawler
#pragma once
// トレンドの集積で使う型。ジャンルと取得方式の並び順が、そのまま画面と一覧の順になる
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tendentia::trend {

enum class Genre : std::uint8_t {
    General,
    Youth,
    News,
    Stock,
    Tech,
    Ai,
    Gadget,
    Game,
    Anime,
    Manga,
    Novel,
    Book,
    Music,
    Celebrity,
    Entertainment,
    Fashion,
    Drink,
    PackagedFood,
    Food,
    Restaurant,
    Meme,
    App,
    Life,
    Global,
};
inline constexpr std::size_t kGenreCount = 24;

[[nodiscard]] const std::array<Genre, kGenreCount>& all_genres();
[[nodiscard]] std::span<const std::string_view> genre_ids(); // all_genres() と同じ順
[[nodiscard]] std::string_view genre_id(Genre genre);
[[nodiscard]] std::string_view genre_label(Genre genre);
[[nodiscard]] std::optional<Genre> genre_from_id(std::string_view id);

enum class SourceKind : std::uint8_t {
    Rss,          // RSS 1.0 / 2.0 / Atom。並び順を順位とみなす
    AppleTop,     // Apple のランキング JSON
    WikipediaTop, // Wikimedia の前日の閲覧数
    AnilistAnime,
    AnilistManga,
    HackerNewsTop,
    NarouRanking, // 小説家になろうの公式 API
};
[[nodiscard]] std::span<const std::string_view> source_kind_ids();
[[nodiscard]] std::string_view source_kind_id(SourceKind kind);
[[nodiscard]] std::optional<SourceKind> source_kind_from_id(std::string_view id);

struct Source {
    std::string id;
    std::string name;
    Genre genre = Genre::General;
    SourceKind kind = SourceKind::Rss;
    std::string url;
    bool is_enabled = true;

    bool operator==(const Source&) const = default;
};

// 取得した 1 件。順位は 1 から
struct RawItem {
    std::int64_t rank = 0;
    std::string title;
    std::optional<std::string> subtitle;
    std::optional<std::string> url;
    std::optional<std::string> metric; // "1000+ 検索" のような表示の文字列
};

enum class MovementStatus : std::uint8_t { New, Up, Down, Same, Unknown };

struct Movement {
    MovementStatus status = MovementStatus::Unknown;
    std::optional<std::int64_t> delta; // 前回の順位 - 今回の順位。new と unknown には無い

    bool operator==(const Movement&) const = default;
};

struct ItemRow {
    RawItem item;
    std::string key;
    Movement movement;
    std::optional<std::string> first_seen_at; // 残っている履歴の中で、初めて見えた時刻
};

struct SourceRanking {
    Source source;
    std::optional<std::string> fetched_at; // 表示している取得の時刻 (成功した最新)
    std::optional<std::string> error;      // 最新の巡回が失敗していれば、その内容
    std::vector<ItemRow> items;
};

struct CrossHitSource {
    std::string source_id;
    std::string name;
    Genre genre = Genre::General;
    std::int64_t rank = 0;
};

// 2 つ以上の別のサイトに出ている話題
struct CrossHit {
    std::string key;
    std::string title;
    std::vector<CrossHitSource> sources;
};

enum class HighlightReason : std::uint8_t { Cross, New, Up };

struct Highlight {
    std::string title;
    std::optional<std::string> url;
    std::string source_name;
    std::int64_t rank = 0;
    std::vector<HighlightReason> reasons;
};

struct GenreRanking {
    Genre genre = Genre::General;
    std::vector<Highlight> highlights;
    std::vector<SourceRanking> sources;
};

struct Overview {
    std::optional<std::string> last_crawled_at;
    std::vector<CrossHit> cross_hits;
    std::vector<GenreRanking> genres;
};

} // namespace tendentia::trend
