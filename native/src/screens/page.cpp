// Domain: trend-crawler
#include "screens/page.h"

namespace tendentia::screens {
namespace {

using portus::markup::html;
using portus::markup::Html;

} // namespace

Html page(bool can_edit) {
    const Html refresh =
        can_edit ? html(R"(<button id="refresh" type="button" data-refresh="">{}</button>)",
                        "今すぐ巡回")
                 : Html();
    const Html settings = can_edit
                              ? html(R"(<details class="tc-settings" id="settingsPanel">)"
                                     R"(<summary>{}</summary><div id="settings"></div></details>)",
                                     "巡回するソースの設定")
                              : Html();
    const Html outlook_tab =
        can_edit
            ? html(R"(<button type="button" class="wl-subtab" data-mode="outlook">{}</button>)",
                   "🔭 見通し")
            : Html();
    const Html outlook =
        can_edit ? html(R"(<div id="outlook" class="hidden"><div class="empty">{}</div></div>)",
                        "読み込み中…")
                 : Html();
    return html(
        R"(<!doctype html><html lang="ja"><head><meta charset="utf-8">)"
        R"(<meta name="viewport" content="width=device-width, initial-scale=1"><title>Tendentia</title>)"
        R"(<link rel="stylesheet" href="/style.css"><script type="module" src="/app.js"></script></head>)"
        R"(<body><main class="td-shell"><header class="td-brand"><h1>Tendentia</h1>)"
        R"(<span>いろいろなジャンルの「いま流行っているもの」を集めて、興味の度合いで並べる</span></header>)"
        R"(<div class="tc-view foundation-form"><header class="tc-header"><div><h2>📈 トレンド</h2>)"
        R"(<p>ニュース・株価・IT・AI・ガジェット・ゲーム・アニメ・マンガ・小説・芸能・ファッション・食品・)"
        R"(外食・ネットミームなど 24 ジャンルのランキングとニュースを定期的に巡回し、前回からの順位の動きと)"
        R"(注目をジャンル別に並べます。</p></div><div class="tc-header-actions">)"
        R"(<span id="account" class="td-account"></span>{}<span id="status" class="muted"></span></div></header>)"
        R"(<nav class="tc-mode worklog-subtabs">)"
        R"(<button type="button" class="wl-subtab active" data-mode="map">🫧 マップ</button>)"
        R"(<button type="button" class="wl-subtab" data-mode="list">☰ リスト</button>{}</nav>)"
        R"(<div id="tendency"></div><div id="map"><div class="empty">読み込み中…</div></div>)"
        R"(<div id="list" class="hidden"><div class="empty">読み込み中…</div></div>{}{})"
        R"(</div></main></body></html>)",
        refresh, outlook_tab, outlook, settings);
}

Html account(const AccountView& view) {
    if (view.user_name) {
        return html(R"(<span class="td-account-name">{} さん</span>)"
                    R"(<button type="button" class="ghost" data-logout>ログアウト</button>)"
                    R"(<span id="accountStatus" class="muted"></span>)",
                    *view.user_name);
    }
    return html(R"(<button type="button" data-login="{}">Cernere でログイン</button>)"
                R"(<span id="accountStatus" class="muted"></span>)",
                view.cernere_url);
}

} // namespace tendentia::screens
