# データの導入と移行

## 目的

Castra の service-bootstrap 契約に従い、Excubitor が Tendentia を clone・セットアップ・データ移行できるようにする。
あわせて、2026-10-14 まで Memoria にあったトレンド機能のデータ (巡回の履歴・興味の設定・開いた記録・当時の AI 要約) を
Tendentia へ 1 回だけ移す手段を持つ。

## 移行形式

1 つの JSON ファイル。Node 版は `scripts/site/data-bundle.mjs`、C++ 版は `native/src/transfer/data_bundle.h` が読み書きし、互いのファイルを読める。

```json
{ "service": "tendentia", "format": "tendentia-data", "version": 2, "persistentData": true,
  "exportedAt": "...", "data": { "settings": [], "snapshots": [], "items": [], "clicks": [], "userInterests": [], "userClicks": [] } }
```

- `settings`: `app_settings` のうち `trend_crawler.*` の行だけ (他の設定は運ばない)。
- `snapshots` は id を保ったまま運び、`items` は `snapshot_id` で参照する。存在しない取得を指す行は受け付けない。
- `userInterests` と `userClicks` は、Cernere でログインした人ごとの興味と開いた記録。版 1 のファイルには無く、空として読む。
- 余分な項目・他サービスの移行ファイル・版の違うものは受け付けない。上限 512 MB。
- 稼働中 DB の生ファイルは写さず、行を読み出して書く。

## 手順

Excubitor が呼ぶ (`excubitor.bootstrap.json`)。いずれも shell を介さず、対話入力なし。

- `scripts/site/setup.mjs`: `npm ci --include=dev` → 型チェック → ビルド → `data/` を用意。既存データは触らない。
- `scripts/site/export-data.mjs --output <絶対パス>`: 停止中の DB を移行ファイルに書く。出力が既にあれば失敗。
  DB がまだ無ければ空の各表を明示して書く。
- `scripts/site/import-data.mjs --input <絶対パス> --sha256 <64 桁>`: sha256・所有サービス・形式版・行の形を確かめ、
  1 トランザクションで書き込む。トレンドのデータが既にあれば断る。失敗したら書き込みは残らず、
  その import で新しく作った DB ファイルは消す。

Memoria からの移行 (1 回きり):

1. Tendentia を `start:false` で導入する (setup まで。起動すると巡回が始まり、import が「既にデータがある」で断る)。
2. `node scripts/migrate-from-memoria.mjs --memoria-db <Memoria の memoria.db> --output <絶対パス>` で移行ファイルを作る。
   Memoria の DB は読み取り専用で開き、トレンドの表と `trend_crawler.*` だけを読む。出力に sha256 が出る。
3. `import-data.mjs` (Excubitor の data-import) で取り込み、Tendentia を起動する。
4. Memoria 側のトレンド機能を外す。Memoria の DB に残った表は消さない (戻すときの元データ)。

## C++ 版のコマンド

`tendentia-server` が同じことをする。データの置き場所は `TENDENTIA_DATA_DIR` (無ければ作業フォルダの `data/`)。

| コマンド | Node 版のスクリプト |
|---|---|
| `data-export --output <絶対パス>` | `scripts/site/export-data.mjs` |
| `data-import --input <絶対パス> --sha256 <64 桁>` | `scripts/site/import-data.mjs` |
| `memoria-export --memoria-db <絶対パス> --output <絶対パス>` | `scripts/migrate-from-memoria.mjs` |

- 書き出したファイルは、中身を書く前に持ち主だけが読めるようにする。途中で書けなくなったら消す。
- データが既にあるかの検査と書き込みは、1 つのトランザクションで行う。
- Excubitor の契約は、入口が `scripts/` の `.mjs` であることを求める。そのため入口のファイルは残し、本番の切り替えのときに、中身を上のコマンドを呼ぶだけの形へ替える。それまでは Node 版のまま。

## 制約

- 秘密・端末 ID は運ばない (このサービスは持たない)。
- 移行元のデータ削除は自動化しない。
