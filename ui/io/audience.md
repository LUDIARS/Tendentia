# 年代と人の数 (`audience`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#audience`。Tendentia 自身の画面でだけ開ける

必須パーツ:

- `audience-view`: 分野ごとに、届きうる人の数の目安を知ります。

## 読む

### `audience.get`

公の統計から見積もった、年代と、分野ごとの人の数。段は `read`。使うパーツ: `audience-view`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_outlook)。 想定する口: `GET /api/trend-crawler/audience`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `hobbies[].ages[].band` | `teens` `twenties` `thirties` `forties` `fifties` `sixties` `seventies` | 必ず |
| `hobbies[].ages[].people` | 文字 | 必ず |
| `hobbies[].ages[].percent` | 整数 | 必ず |
| `hobbies[].confidence` | `high` `middle` `low` | 必ず |
| `hobbies[].high` | 文字 | 必ず |
| `hobbies[].hobby` | `game` `manga` `reading` `music` | 必ず |
| `hobbies[].low` | 文字 | 必ず |
| `hobbies[].people` | 文字 | 必ず |
| `publications[].edition` | 文字 | 必ず |
| `publications[].name` | 文字 | 必ず |
| `usual[].band` | `teens` `twenties` `thirties` `forties` `fifties` `sixties` `seventies` | 必ず |
| `usual[].highPercent` | 整数 | 必ず |
| `usual[].lowPercent` | 整数 | 必ず |
| `usual[].percent` | 整数 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。

## 移る先

`#audience`、`#outlook`、`#outlook-scores`、`#research`、`#x-settings`
