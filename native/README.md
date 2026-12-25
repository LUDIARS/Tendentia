# Tendentia の C++ 版

Node 版 (`src/`) を置き換えるための実装。順番と決まりは [spec/plan/cpp-port.md](../spec/plan/cpp-port.md)。
本番は Node 版のまま。切り替えと Node 版の削除は、持ち主の返事をもらってから行う。

```sh
git submodule update --init lib/portus lib/lapilli lib/lorica
cd native
cmake --preset verify && cmake --build --preset verify && ctest --preset verify
```

- 要るもの: CMake 3.24 以上、Ninja、OpenSSL 3、C++23 のコンパイラ (clang 19、GCC 13、MSVC)。SQLite はハッシュを決めて取得する。
- preset: `ninja-dev`、`verify` (警告はエラー)、`asan-ubsan`、`tsan`。
- 書き方は AIFormat の `cpp/RULE_CODE_CPP.md`。`.clang-format`、`.clang-tidy`、`cmake/LudiarsCxxBaseline.cmake` はその写しなので、ここでは直さない。

| 場所 | 中身 |
|---|---|
| `src/support/` | 失敗の型、環境変数、パス、時刻 |
| `src/store/` | `tendentia.db` を開き、表をそろえる。要求ごとに接続を貸す |
| `src/trend/` | 比較キー、順位の動き、注目、興味、マップ、設定の形、応答の JSON。DB は知らない |
| `src/trend_store/` | 取得の記録、設定、開いた記録の読み書きと、一覧と傾向の組み立て |
| `src/trend_source/` | 取得元 7 種類の応答を一覧にする。通信は差し替えられる |
| `src/crawl/` | 巡回 1 回分、サイトごとの間隔、巡回を受け持つスレッド |
| `src/access/` | だれの、どの要求を通すか。公開の入口、同じ端末の判定、Cloudflare Access の JWT |
| `src/grok/` | Grok に頼む 8 つの調べもの。Concordia へ頼み、終わりを待って答えを受け取る ([仕様](../spec/feature/grok-jobs.md))。まだどこからも起こさない |
| `src/login/` | Cernere のログイン。交換、途中の試み、ログインしている人、操作ごとの許可 |
| `src/morning/` | 朝の報告とその集計、年代別の一覧の比較。サービスとは別のコマンド ([仕様](../spec/feature/morning-report.md)) |
| `src/replica/` | 写し。collector の書き出しと、viewer が取りに行って入れるところ |
| `src/runtime/` | 起動の設定 |
| `src/screens/` | 画面の HTML ([仕様](../spec/feature/screens.md))。ブラウザ側は `web/app.js` と `web/login.js` |
| `src/transfer/` | データの書き出しと取り込み、Memoria からの移行 ([仕様](../spec/feature/data-migration.md)) |
| `src/app/` | HTTP の経路、応答の使い回し、画面のファイル、`main()` |
| `tests/`、`testing/` | 単体テストと、その枠 |
| `tools/` | Unicode の記号の表と、Node 版を動かして作る見本 (`tests/*/golden/`) の作り直し。`tests/morning/golden/` だけは、このリポに無いスクリプトで作った |
| `browser/` | 本物の Chrome で画面を操作する (`node browser/run.mjs --native <tendentia-server> --chrome <Chrome>`) |
| `parity/` | Node 版と並べて動かし、DB と応答を比べる (`run.mjs` は応答と DB、`transfer.mjs` はデータの書き出しと取り込み。`--native <tendentia-server>` を付けて動かす。先にリポの直下で `npm ci`) |
