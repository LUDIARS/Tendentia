# 見通し (`outlook`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

話題がこれから残るかどうかの見込みです。Tendentia を動かしている端末だけで見られます。

開く所: `#outlook`、メニューにある。Tendentia 自身の画面でだけ開ける

必須パーツ:

- `outlook-topics`: どの話題が残りそうかを、広がりの大きい順に見ます。

## 読む

### `outlook.list`

話題ごとの、これから残る見込み。広がりの大きい順。段は `read`。使うパーツ: `outlook-topics`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_outlook)。 想定する口: `GET /api/trend-crawler/outlook`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `day` | 文字 (空あり) | 必ず |
| `ready` | 真偽 | 必ず |
| `stayShortage` | 文字 (空あり) | 必ず |
| `topics[].ageLabel` | 文字 | 必ず |
| `topics[].genreLabel` | 文字 | 必ず |
| `topics[].key` | 文字 | 必ず |
| `topics[].momentumLabel` | 文字 | 必ず |
| `topics[].siteCount` | 整数 | 必ず |
| `topics[].stay.day1.highPercent` | 整数 | 無い時がある |
| `topics[].stay.day1.lowPercent` | 整数 | 無い時がある |
| `topics[].stay.day1.percent` | 整数 | 無い時がある |
| `topics[].stay.day3.highPercent` | 整数 | 無い時がある |
| `topics[].stay.day3.lowPercent` | 整数 | 無い時がある |
| `topics[].stay.day3.percent` | 整数 | 無い時がある |
| `topics[].stay.day7.highPercent` | 整数 | 無い時がある |
| `topics[].stay.day7.lowPercent` | 整数 | 無い時がある |
| `topics[].stay.day7.percent` | 整数 | 無い時がある |
| `topics[].title` | 文字 | 必ず |

1 件も無い時: 「話題はありません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。

割合は、画面で計算しないように 0〜100 の整数で返す。

## 移る先

`#audience`、`#outlook`、`#outlook-scores`、`#outlook-topic`、`#research`、`#x-settings`
