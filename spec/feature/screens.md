# 画面 (C++ 版)

> 所属ドメイン: `trend-crawler`

## 目的

TypeScript も、画面の組み立ても使わずに、マップ、リスト、設定、傾向、ログインの画面を出す。
見た目 (`web/style.css`) と操作は Node 版と同じにする。

## 分担

- **C++ (`native/src/screens/`)** が HTML を作る。マップの割り付け、保存したマップの操作、言葉、設定の誤りの説明もここで決める。
- **`web/app.js` と `web/login.js`** は手書きの JS。部品を取って差し込み、押された操作を送る。ログインの別窓だけは、ブラウザの中で行う。ビルドは要らない。

HTML は `portus::markup` だけで作るので、取得した題名や URL がタグや script になることは無い。
値の要る `style` は書けないため、数だけから作った値を `data-style` に入れ、`web/app.js` が `style` に移す。

## 経路

| 経路 | 返すもの |
|---|---|
| `GET /` (知らないパスも) | 画面の枠。設定と巡回のボタンは、変更できる端末だけに出す |
| `GET /app.js`、`/login.js`、`/style.css` | `web/` のファイル |
| `GET /screen/account` | ログインかログアウトのボタン。ログインの口が無ければ空 |
| `GET /screen/tendency` | ログインした本人の傾向。ほかの人には空 |
| `GET /screen/map?width=&do=&value=&renaming=` | マップ。`do` があれば、選び方を変えて cookie に残す |
| `GET /screen/list?genre=` | リスト。巡回しているかを `x-tendentia-busy` で返す |
| `GET /screen/outlook` | 見通し ([話題の予測](trend-forecast.md))。collector の、変更できる端末だけ |
| `PUT /screen/outlook/research` | Grok と Claude に頼む仕事の入切と上限を保存する。同じ端末だけ |
| `PUT /screen/outlook/x` | X から取る量と月の上限額を保存する ([X の件数と標本](x-sample.md))。同じ端末だけ |
| `GET /screen/settings`、`/screen/settings/source` | 設定の欄と、足す行。変更できる端末だけ |
| `PUT /screen/settings` | 設定の JSON を確かめて保存し、保存した欄を返す。誤りは、直すところを日本語で返す |

興味、開いた記録、巡回、ログインの書き込みは、これまでの `/api/*` を使う。

## 決まり

- 見せてよい範囲は `/api/*` と同じ判定で決める。本人の分を読むときは、Cernere に登録してある API の操作 (`tendentia.personal.map` など) として許可を取る。Cernere の設定は変えなくてよい。
- マップの選び方の cookie (`td_maps`) は、名前も形も Node 版と同じ。切り替えても残る。変わるのはその人の cookie だけなので、`GET` で受ける。
- 時刻は日本時間で出す (Node 版は見ている端末の時間)。

## 確かめ方

- マップの割り付けと、保存したマップの操作は、Node 版の画面を動かして作った見本と同じになるかを比べる (`native/tools/generate_screen_golden.mjs`)。
- `native/browser/run.mjs` が、本物の Chrome でひととおり操作し、はみ出しと重なり、保存された結果、画面の中の失敗を確かめる (CI)。
