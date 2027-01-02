# 見込みの当たり方 (`outlook-scores`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#outlook-scores`。Tendentia 自身の画面でだけ開ける

必須パーツ:

- `score-view`: 見込みを目安にしてよいかを決めます。

## 読む

### `outlook.scores`

これまでの見込みの当たり方。段は `read`。使うパーツ: `score-view`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_outlook)。 想定する口: `GET /api/trend-crawler/outlook/scores`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `ahead.amount` | 並び | 必ず |
| `ahead.amount[].count` | 整数 | 必ず |
| `ahead.amount[].days` | `1` `3` `7` | 必ず |
| `ahead.amount[].inRangePercent` | 整数 | 必ず |
| `ahead.amount[].miss` | 数 | 必ず |
| `ahead.amount[].unchangedMiss` | 数 | 必ず |
| `ahead.amount[].useful` | 真偽 | 必ず |
| `ahead.stay` | 並び | 必ず |
| `ahead.stay[].count` | 整数 | 必ず |
| `ahead.stay[].days` | `1` `3` `7` | 必ず |
| `ahead.stay[].miss` | 数 | 必ず |
| `ahead.stay[].overallMiss` | 数 | 必ず |
| `ahead.stay[].unchangedMiss` | 数 | 必ず |
| `ahead.stay[].useful` | 真偽 | 必ず |
| `replay.amount` | 並び | 必ず |
| `replay.amount[].count` | 整数 | 必ず |
| `replay.amount[].days` | `1` `3` `7` | 必ず |
| `replay.amount[].inRangePercent` | 整数 | 必ず |
| `replay.amount[].miss` | 数 | 必ず |
| `replay.amount[].unchangedMiss` | 数 | 必ず |
| `replay.amount[].useful` | 真偽 | 必ず |
| `replay.stay` | 並び | 必ず |
| `replay.stay[].count` | 整数 | 必ず |
| `replay.stay[].days` | `1` `3` `7` | 必ず |
| `replay.stay[].miss` | 数 | 必ず |
| `replay.stay[].overallMiss` | 数 | 必ず |
| `replay.stay[].unchangedMiss` | 数 | 必ず |
| `replay.stay[].useful` | 真偽 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。

## 移る先

`#audience`、`#outlook`、`#outlook-scores`、`#research`、`#x-settings`
