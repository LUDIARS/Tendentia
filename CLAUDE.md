# Tendentia — Claude Code ルール

LUDIARS 短縮コード: **Td**。トレンドの集積とトレンドマップの常駐サービス (Node + Hono + better-sqlite3)。
概要は [README.md](README.md)、仕様は `spec/feature/`、ドメインは `spec/domains/`。

## 作業

- 実装はローカル `main` 起点の task worktree で行い、Revisor local PR で提出する (GitHub PR・直 push はしない)。
- 起動・再起動は Excubitor 経由で本体 checkout からだけ行う。worktree から起動しない。
- 共通規約は `coding-conventions` skill。ドメイン (`src/trend/`) は他から状態を書き換えさせない。

## 構成の約束

- ポート番号は `excubitor.catalog.yaml` が正本。コードに既定値を持たない。
- 常駐は事前ビルド (`npm run build`) した `node dist/server.js`。tsx は使わない (2026-10-14 neco)。テストは Node 24+ の
  型除去で `node --test` が `.ts` を直接読む。相対 import は `.ts` 拡張子で書き、型だけの import は `import type`。
  enum・引数プロパティ (`constructor(private x)`) など消せない構文は使わない (tsconfig の `erasableSyntaxOnly` で検出)。
- LLM は、トレンド解析の理由と背景の文章に限って使う (`spec/plan/cpp-port.md`)。巡回、注目、数字、予測には使わない (決まったルールと式で出す)。
- C++ 版は `native/` (移植中。本番は Node 版)。書き方は AIFormat の `cpp/RULE_CODE_CPP.md`、作業用の枝は `feat/cpp-native`。
- 個人データ (開いた記録・興味の設定) は `data/tendentia.db` に閉じる。
- 表を変えたら `scripts/site/data-bundle.mjs` の `SCHEMA_SQL` も合わせる (一致はテストで確かめる)。
- 新しいファイルは `spec/domains/*.domain.json` のどれかの `membership` に入れる (pathPattern は `(^|/)` で書く)。
- 役割は 2 つ: 本社の collector (`tendentia`、巡回・変更) と AWS の viewer (`tendentia-viewer`、写しを見せるだけ)。
  写しは `src/trend/replica/`。開いた記録 (`trend_clicks`) は写さない (本社に閉じる)。
- viewer は Cernere の scoped grant に束縛した opaque session を使う。個人操作は SDK のオンライン許可と
  DB 実行直前の本人所有権を必須にする。人ごとの記録は本人以外に見せず、写しにも入れない (`spec/feature/personal-login.md`)。
