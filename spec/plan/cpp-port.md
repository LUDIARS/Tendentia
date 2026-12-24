# C++ への移植

## 目的

Tendentia を Node / TypeScript から C++23 へ移し、外部ソースによるトレンド解析 (予測、理由、背景、刺さっている層と母数) を
同じサービスに入れる。画面も TypeScript を使わずに作り直す。

## 決めたこと

- 置き場所は `native/`、実行ファイルは `tendentia-server`。`src/` の Node 版は、C++ 版が本番で動くまで消さない。
- HTTP、JSON、ログ、署名の検証は Portus、SQLite の口は Lapilli の `cpp/sqlite`、守りは Lorica を使う。同じものをここに作らない。
- DB は今の `tendentia.db` をそのまま使う。表と索引の文は Node 版と 1 文字も変えず、解析の表は足すだけにする。
- 環境変数、ポート、公開の入口、2 つの役割 (collector / viewer) は変えない。
- 応答の状態、本文、`content-type`、`cache-control` は Node 版と同じにする。gzip は付けない (Cloudflare が付ける)。
- 作業用の枝は `feat/cpp-native`。小さい PR で積む。

## 段

| 段 | 中身 |
|---|---|
| P0 | ビルド、CI、起動の設定、`/health`、DB の表 |
| P1 | JS と同じ結果の文字列の処理、XML、文字コード、公開の取得。Memoria の C++ 版にあるものを共通の部品にして使う |
| P2 | 計算だけの部分: 比較キー、順位の動き、注目、興味、マップ、一覧 |
| P3 | 取得元 7 種類、サイトごとの間隔、巡回、定期の実行 |
| P4 | HTTP の経路、入口の判定、Cloudflare Access の JWT、応答の使い回し |
| P5 | 写しの書き出しと取り込み |
| P6 | Cernere のログイン |
| P7 | データの導入と移行 |
| P8 | 画面 |
| P9 | トレンド解析 |
| P10 | 本番の切り替え、Node 版の削除 (どちらも 持ち主の返事をもらってから) |

## 確かめ方

- 単体テスト (`ctest`)。Linux は clang 19 と GCC 13、ASan + UBSan、TSan。Windows は MSVC。
- `native/parity/run.mjs` が Node 版と C++ 版を並べて動かし、DB の形と HTTP の応答を比べる。

## トレンド解析の決まり

- 数字 (件数、年代の偏り、母数、予測) は公式のデータと決まった式だけで出す。根拠が足りなければ「出せない」とする。
- LLM は、理由と背景の**文章に限って**使う。証拠の番号が付かない文は捨てる。LLM が止まっても、数字と予測は出る。
- 個人の投稿の本文、アカウント、投稿の URL、1 人ごとの年代や属性の判定は保存しない。残すのは集団の集計だけ。
- 解析は collector だけで動かし、写し (viewer) には入れない。
