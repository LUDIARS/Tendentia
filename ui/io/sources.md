# 集めるサイト (`sources`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#sources`、メニューにある

必須パーツ:

- `crawler-form`: どのくらいの間隔で、何件集めるかを決めます。
- `source-list`: どのサイトから集めているかを見て、直す物を選びます。

## 読む

### `access.get`

この端末と、この人にできる事。段は `read`。使うパーツ: `crawler-form`、`source-list`

今の口: `GET /api/trend-crawler/access`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canEdit` | 真偽 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

### `crawler.get`

集める間隔と、集めるサイトの一覧。段は `read`。使うパーツ: `crawler-form`、`source-list`

今の口: `GET /api/trend-crawler/config`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `defaultsVersion` | 整数 | 必ず |
| `enabled` | 真偽 | 必ず |
| `intervalHours` | 整数 | 必ず |
| `itemsPerSource` | 整数 | 必ず |
| `retentionDays` | 整数 | 必ず |
| `sources` | 並び | 必ず |
| `sources[].enabled` | 真偽 | 必ず |
| `sources[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `sources[].id` | 文字 | 必ず |
| `sources[].kind` | `rss` `apple_top` `wikipedia_top` `anilist_anime` `anilist_manga` `hn_top` `narou_ranking` | 必ず |
| `sources[].name` | 文字 | 必ず |
| `sources[].url` | 文字 | 必ず |

1 件も無い時: 「集めるサイトはありません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

## 行う

### `crawler.save`

集め方とサイトの一覧を、まとめて置き換える。段は `write`。使うパーツ: `crawler-form`

今の口: `PUT /api/trend-crawler/config`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `enabled` | 真偽 | 必須 | 入力欄「自動で集める」 |
| `intervalHours` | 整数 | 必須 | 入力欄「間隔 (時間)」 |
| `itemsPerSource` | 整数 | 必須 | 入力欄「1 サイトの件数」 |
| `retentionDays` | 整数 | 必須 | 入力欄「記録を残す日数」 |
| `defaultsVersion` | 整数 | 任意 | `{$reads.config.defaultsVersion}` |
| `sources` | 形の決まらない値 | 必須 | `{$reads.config.sources}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `この Tendentia は閲覧専用です (変更は本社の Tendentia で)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `公開 URL からは閲覧だけできます (変更はこの端末から)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `invalid trend-crawler config`: 間隔は 1〜24、件数は 1〜50、日数は 1〜365 の整数で入れてください。

`sources` には、読んだ一覧をそのまま入れて返す。ほかの人が同じ時にサイトを直すと、後の方が勝つ。

## 移る先

`#source`、`#source-new`
