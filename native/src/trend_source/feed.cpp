// Domain: trend-crawler
#include "trend_source/ranking_builder.h"

#include <portus/web/net/web_url.hpp>
#include <portus/web/text/utf8.hpp>
#include <portus/web/xml/loose_parser.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace tendentia::trend_source {
namespace {

namespace js = portus::web::js;
using portus::web::xml::Node;

// "&…;" の中身を 1 文字にする。知らない名前と、範囲の外の番号は nullopt
std::optional<char32_t> character_of(std::string_view body) {
    constexpr std::array<std::pair<std::string_view, char32_t>, 6> kNamed{{{"nbsp", U' '},
                                                                           {"amp", U'&'},
                                                                           {"lt", U'<'},
                                                                           {"gt", U'>'},
                                                                           {"quot", U'"'},
                                                                           {"apos", U'\''}}};
    if (!body.starts_with('#')) {
        const auto found =
            std::ranges::find(kNamed, body, [](const auto& entry) { return entry.first; });
        return found == kNamed.end() ? std::nullopt : std::optional(found->second);
    }
    const bool is_hex = body.starts_with("#x");
    body.remove_prefix(is_hex ? 2 : 1);
    std::uint32_t code = 0;
    const auto [end, error] =
        std::from_chars(body.data(), body.data() + body.size(), code, is_hex ? 16 : 10);
    constexpr std::uint32_t kLastCodePoint = 0x10FFFF;
    if (error != std::errc{} || end != body.data() + body.size() || code > kLastCodePoint)
        return std::nullopt;
    return static_cast<char32_t>(code);
}

// 文字参照を 1 回だけ文字に戻す (はてブの RSS は、日本語を &#x…; で送ってくる)
std::string decode_references(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    while (!text.empty()) {
        const std::size_t start = text.find('&');
        out += text.substr(0, start);
        if (start == std::string_view::npos) break;
        text.remove_prefix(start);
        const std::size_t end = text.find(';');
        const std::optional<char32_t> character =
            end == std::string_view::npos ? std::nullopt : character_of(text.substr(1, end - 1));
        if (character) {
            js::append_utf8(out, *character);
            text.remove_prefix(end + 1);
        } else {
            out += '&';
            text.remove_prefix(1);
        }
    }
    return out;
}

// text.replace(/<[^>]+>/g, '')
std::string strip_tags(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const std::size_t start = text.find('<');
        const std::size_t end = start == std::string_view::npos ? start : text.find('>', start + 1);
        if (end == std::string_view::npos) return out.append(text);
        const bool is_tag = end > start + 1;
        out += text.substr(0, is_tag ? start : end + 1);
        text.remove_prefix(end + 1);
    }
    return out;
}

std::string clean(std::string_view text) {
    return js::collapse_whitespace(strip_tags(decode_references(text)));
}

// その名前の最初の子の文。無ければ空
std::string first_text(const Node& node, std::string_view name) {
    const std::vector<Node>& children = node.all(name);
    return children.empty() ? std::string() : clean(children.front().text());
}

std::optional<std::string> web_address(std::string_view text) {
    const auto url = portus::web::net::parse_web_url(text);
    if (!url || !portus::web::net::is_http(*url)) return std::nullopt;
    return url->href();
}

// 中身のある要素だけ。文だけの要素は項目として扱わない
std::vector<const Node*> with_parts(const std::vector<Node>& nodes) {
    std::vector<const Node*> found;
    for (const Node& node : nodes) {
        if (node.has_parts()) found.push_back(&node);
    }
    return found;
}

std::string atom_link(const Node& entry) {
    const std::vector<Node>& links = entry.all("link");
    const std::vector<const Node*> nodes = with_parts(links);
    const auto alternate = std::ranges::find_if(nodes, [](const Node* link) {
        const std::string* relation = link->attribute("rel");
        return relation == nullptr || relation->empty() || *relation == "alternate";
    });
    const Node* chosen = alternate != nodes.end() ? *alternate
                         : nodes.empty()          ? nullptr
                                                  : nodes.front();
    if (chosen != nullptr) {
        if (const std::string* address = chosen->attribute("href")) return *address;
    }
    return links.empty() ? std::string() : links.front().text();
}

// Google トレンドの項目は、リンクがフィード自身を指す。最初の関連ニュースの URL を使う
std::optional<std::string> related_news(const Node& item) {
    const std::vector<const Node*> news = with_parts(item.all("news_item"));
    return news.empty() ? std::nullopt : web_address(first_text(*news.front(), "news_item_url"));
}

std::optional<std::string> metric_of(const Node& item) {
    if (const std::string traffic = first_text(item, "approx_traffic"); !traffic.empty())
        return traffic + " 検索";
    if (const std::string bookmarks = first_text(item, "bookmarkcount"); !bookmarks.empty())
        return bookmarks + " users";
    return std::nullopt;
}

// 空でない要素があるか。同じ名前が 2 つ以上なら、あることにはなるが、中は読まない (Node 版と同じ)
struct Container {
    bool is_present = false;
    const Node* node = nullptr;
};

Container find_container(const Node* parent, std::string_view name) {
    if (parent == nullptr) return {};
    if (const Node* only = parent->only(name))
        return {.is_present = only->has_parts() || !only->text().empty(), .node = only};
    return {.is_present = !parent->all(name).empty(), .node = nullptr};
}

struct Entries {
    std::vector<const Node*> nodes;
    bool is_atom = false;
};

std::optional<Entries> find_entries(const Node& document) {
    const auto entries_of = [](const Container& found, std::string_view name) {
        return found.node == nullptr ? std::vector<const Node*>()
                                     : with_parts(found.node->all(name));
    };
    if (const Container rdf = find_container(&document, "RDF"); rdf.is_present)
        return Entries{.nodes = entries_of(rdf, "item"), .is_atom = false};
    if (const Container channel = find_container(document.only("rss"), "channel");
        channel.is_present) {
        return Entries{.nodes = entries_of(channel, "item"), .is_atom = false};
    }
    if (const Container feed = find_container(&document, "feed"); feed.is_present)
        return Entries{.nodes = entries_of(feed, "entry"), .is_atom = true};
    return std::nullopt;
}

} // namespace

support::Expected<Ranking> parse_feed(std::string_view xml, std::size_t limit) {
    Node document;
    try {
        document = portus::web::xml::parse_loose(xml);
    } catch (const std::runtime_error& error) {
        return support::failure(error.what());
    }
    const std::optional<Entries> entries = find_entries(document);
    if (!entries) return support::failure("RSS / Atom として読めませんでした");
    Ranking ranking;
    for (const Node* node : entries->nodes) {
        if (ranking.size() >= limit) break;
        std::string title = first_text(*node, "title");
        if (title.empty()) continue;
        const bool is_google_trend = !node->all("approx_traffic").empty();
        add_item(ranking, {.rank = 0,
                           .title = std::move(title),
                           .subtitle = std::nullopt,
                           .url = is_google_trend    ? related_news(*node)
                                  : entries->is_atom ? web_address(atom_link(*node))
                                                     : web_address(first_text(*node, "link")),
                           .metric = metric_of(*node)});
    }
    return ranking;
}

} // namespace tendentia::trend_source
