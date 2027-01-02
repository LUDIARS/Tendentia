# 集めるサイト 1 つ (`source`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#source`。Tendentia 自身の画面でだけ開ける

受け取る値 (`#source?名前=値`): `id`

必須パーツ:

- `source-form`: 集められなくなったサイトの URL を直すか、消します。

## 読む

### `access.get`

この端末と、この人にできる事。段は `read`。使うパーツ: `source-form`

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

集める間隔と、集めるサイトの一覧。段は `read`。使うパーツ: `source-form`

今の口: `GET /api/trend-crawler/config`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sources[].enabled` | 真偽 | 必ず |
| `sources[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `sources[].id` | 文字 | 必ず |
| `sources[].kind` | `rss` `apple_top` `wikipedia_top` `anilist_anime` `anilist_manga` `hn_top` `narou_ranking` | 必ず |
| `sources[].name` | 文字 | 必ず |
| `sources[].url` | 文字 | 必ず |

1 件も無い時: 「このサイトは、もうありません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

## 行う

### `sources.save`

集めるサイト 1 つを直す。段は `write`。使うパーツ: `source-form`

**Tendentia (C++) に、まだ口が無い。** 今は設定の全部をまとめて送る口しか無い。1 つだけを直せば、同じ時に直した人の分を消さない。 想定する口: `PUT /api/trend-crawler/sources/{id}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、80 文字まで | 必須 | 入力欄「名前」 |
| `genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必須 | 入力欄「ジャンル」 |
| `kind` | `rss` `apple_top` `wikipedia_top` `anilist_anime` `anilist_manga` `hn_top` `narou_ranking` | 必須 | 入力欄「種類」 |
| `url` | 文字 | 必須 | 入力欄「URL」 |
| `enabled` | 真偽 | 必須 | 入力欄「集める」 |
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `この Tendentia は閲覧専用です (変更は本社の Tendentia で)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `公開 URL からは閲覧だけできます (変更はこの端末から)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `unknown source`: このサイトは、もうありません。
- `名前を入力してください`: 名前を入力してください。
- `http(s) の URL を指定してください`: http(s) の URL を指定してください。
- `Apple ランキングは rss.marketingtools.apple.com の URL が必要です`: Apple ランキングは rss.marketingtools.apple.com の URL が必要です。
- `Wikipedia は https://ja.wikipedia.org のような URL が必要です`: Wikipedia は https://ja.wikipedia.org のような URL が必要です。
- `小説家になろう API (api.syosetu.com/novelapi/api/) の URL が必要です`: 小説家になろう API (api.syosetu.com/novelapi/api/) の URL が必要です。

### `sources.remove`

集めるサイトを 1 つ消す。段は `human`。行う前に確かめる。使うパーツ: `source-form`

**Tendentia (C++) に、まだ口が無い。** 今は、画面で行を消してから設定の全部を送る。 想定する口: `DELETE /api/trend-crawler/sources/{id}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `この Tendentia は閲覧専用です (変更は本社の Tendentia で)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `公開 URL からは閲覧だけできます (変更はこの端末から)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `unknown source`: このサイトは、もうありません。

## 移る先

`#sources`
