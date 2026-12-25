// Domain: trend-analysis
#include "research/page_proof.h"

#include <portus/text.hpp>
#include <portus/util.hpp>
#include <portus/web/net/web_url.hpp>
#include <portus/web/text/lower_case.hpp>
#include <portus/web/text/nfkc.hpp>
#include <portus/web/text/utf8.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace tendentia::research {
namespace {

namespace js = portus::web::js;

struct EntityView {
    std::string_view written;
    std::string_view text;
};
constexpr std::array kEntities{EntityView{"&amp;", "&"},  EntityView{"&lt;", "<"},
                               EntityView{"&gt;", ">"},   EntityView{"&quot;", "\""},
                               EntityView{"&#39;", "'"},  EntityView{"&nbsp;", " "},
                               EntityView{"&#x27;", "'"}, EntityView{"&middot;", "・"}};

bool is_ascii_word(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }

std::string folded(std::string_view text) {
    return js::single_spaced(js::to_lower_case(js::nfkc(portus::utf8_decode_lossy(text))));
}

std::string without_spaces(std::string text) {
    std::erase(text, ' ');
    return text;
}

// 英数字の言葉は、別の語の途中とは合わせない
bool has_word(std::string_view page, std::string_view word) {
    for (std::size_t at = page.find(word); at != std::string_view::npos;
         at = page.find(word, at + 1)) {
        const std::size_t end = at + word.size();
        const bool cuts_before =
            at > 0 && is_ascii_word(word.front()) && is_ascii_word(page[at - 1]);
        const bool cuts_after =
            end < page.size() && is_ascii_word(word.back()) && is_ascii_word(page[end]);
        if (!cuts_before && !cuts_after) return true;
    }
    return false;
}

bool has_name(const std::string& page, const std::string& word) {
    const std::string name = folded(word);
    if (name.empty() || name == " ") return false;
    if (has_word(page, name)) return true;
    const bool is_ascii =
        std::ranges::all_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
    // 日本語の名前は、途中の空白の有無が書き手で違う
    return !is_ascii && without_spaces(page).contains(without_spaces(name));
}

bool has_value(std::string page, const std::string& value) {
    std::string number = folded(value);
    std::erase(page, ',');
    std::erase(number, ',');
    const bool has_digit = std::ranges::any_of(number, [](char c) { return c >= '0' && c <= '9'; });
    return has_digit && has_word(page, number);
}

// mark の後の、最初の引用符の中
std::optional<std::string_view> quoted_after(std::string_view html, std::string_view mark,
                                             std::string_view name) {
    constexpr std::size_t kNear = 200;
    const std::size_t found = html.find(mark);
    if (found == std::string_view::npos) return std::nullopt;
    const std::string_view near = html.substr(found + mark.size(), kNear);
    const std::size_t at = near.find(name);
    if (at == std::string_view::npos) return std::nullopt;
    const std::size_t open = near.find_first_of("\"'", at + name.size());
    if (open == std::string_view::npos) return std::nullopt;
    const std::size_t close = near.find(near[open], open + 1);
    if (close == std::string_view::npos) return std::nullopt;
    return near.substr(open + 1, close - open - 1);
}

// <script> から </script> までのように、中身ごと除く
std::size_t end_of_hidden(std::string_view html, std::size_t open) {
    for (const std::string_view tag : {"script", "style", "noscript"}) {
        if (!portus::to_lower(html.substr(open + 1, tag.size())).starts_with(tag)) continue;
        const std::string closing = "</" + std::string(tag);
        for (std::size_t at = html.find('<', open + 1); at != std::string_view::npos;
             at = html.find('<', at + 1))
            if (portus::to_lower(html.substr(at, closing.size())) == closing) return at;
        return html.size();
    }
    return open;
}

std::optional<EntityView> entity_at(std::string_view html) {
    for (const EntityView& entity : kEntities)
        if (html.starts_with(entity.written)) return entity;
    return std::nullopt;
}

} // namespace

std::string page_text(std::string_view html) {
    std::string text;
    for (std::size_t at = 0; at < html.size();) {
        if (html[at] == '<') {
            const std::size_t close = html.find('>', end_of_hidden(html, at));
            if (close == std::string_view::npos) break;
            text += ' ';
            at = close + 1;
            continue;
        }
        const std::optional<EntityView> entity = entity_at(html.substr(at));
        if (!entity) {
            text += html[at++];
        } else {
            text += entity->text;
            at += entity->written.size();
        }
    }
    return folded(text);
}

std::optional<support::UtcTime> page_time(std::string_view html) {
    struct PlaceView {
        std::string_view mark;
        std::string_view name;
    };
    constexpr std::array kPlaces{
        PlaceView{"article:published_time", "content="}, PlaceView{"\"datePublished\"", ":"},
        PlaceView{"\"dateCreated\"", ":"}, PlaceView{"<time", "datetime="}};
    for (const PlaceView& place : kPlaces) {
        const auto written = quoted_after(html, place.mark, place.name);
        if (!written) continue;
        if (const auto time = support::time_from_iso(*written)) return time;
    }
    return std::nullopt;
}

support::Expected<PageProof> prove_page(const PageClaim& claim, const PageReader& read) {
    const support::Expected<std::string> html = read(claim.url);
    if (!html) return support::failure("ページを開けない: " + html.error().message);
    const std::string page = page_text(*html);
    if (std::ranges::none_of(claim.any_words,
                             [&](const std::string& word) { return has_name(page, word); }))
        return support::failure("ページに話題の言葉が無い");
    if (claim.value && !has_value(page, *claim.value))
        return support::failure("ページに同じ値が無い");
    PageProof proof{.site = portus::web::net::host_name_of(claim.url),
                    .published_at = page_time(*html)};
    if (claim.window) {
        if (!proof.published_at) return support::failure("ページの日時が分からない");
        if (*proof.published_at < claim.window->from || *proof.published_at > claim.window->until)
            return support::failure("ページの日時が期間の外");
    }
    return proof;
}

} // namespace tendentia::research
