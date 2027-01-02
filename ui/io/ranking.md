# 順位 (`ranking`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

ジャンルごと、サイトごとの順位と、前の回からの動きです。

開く所: `#ranking`、メニューにある

必須パーツ:

- `ranking-list`: サイトごとに、何が上がって何が下がったかを見ます。
- `ranking-cross`: いくつものサイトに出ている、大きい話題を見つけます。

## 読む

### `access.get`

この端末と、この人にできる事。段は `read`。使うパーツ: `crawl-now`、`ranking-list`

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

### `trends.ranking`

ジャンルごと、サイトごとの順位。段は `read`。使うパーツ: `crawl-now`、`ranking-cross`、`ranking-list`

今の口: `GET /api/trend-crawler/overview`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `busy` | 真偽 | 必ず |
| `overview.crossHits` | 並び | 必ず |
| `overview.crossHits[].key` | 文字 | 必ず |
| `overview.crossHits[].sources[].name` | 文字 | 必ず |
| `overview.crossHits[].sources[].rank` | 整数 | 必ず |
| `overview.crossHits[].sources[].sourceId` | 文字 | 必ず |
| `overview.crossHits[].title` | 文字 | 必ず |
| `overview.genres` | 並び | 必ず |
| `overview.genres[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `overview.genres[].highlights` | 並び | 必ず |
| `overview.genres[].highlights[].rank` | 整数 | 必ず |
| `overview.genres[].highlights[].reasons` | `cross` `new` `up`の並び | 必ず |
| `overview.genres[].highlights[].sourceName` | 文字 | 必ず |
| `overview.genres[].highlights[].title` | 文字 | 必ず |
| `overview.genres[].highlights[].url` | 文字 (空あり) | 必ず |
| `overview.genres[].label` | 文字 | 必ず |
| `overview.genres[].sources[].error` | 文字 (空あり) | 必ず |
| `overview.genres[].sources[].fetchedAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `overview.genres[].sources[].items` | 並び | 必ず |
| `overview.genres[].sources[].items[].firstSeenAt` | ISO 8601 の時刻 (空あり) | 必ず |
| `overview.genres[].sources[].items[].key` | 文字 | 必ず |
| `overview.genres[].sources[].items[].metric` | 文字 (空あり) | 必ず |
| `overview.genres[].sources[].items[].movement.delta` | 整数 (空あり) | 必ず |
| `overview.genres[].sources[].items[].movement.status` | `new` `up` `down` `same` `unknown` | 必ず |
| `overview.genres[].sources[].items[].rank` | 整数 | 必ず |
| `overview.genres[].sources[].items[].subtitle` | 文字 (空あり) | 必ず |
| `overview.genres[].sources[].items[].title` | 文字 | 必ず |
| `overview.genres[].sources[].items[].url` | 文字 (空あり) | 必ず |
| `overview.genres[].sources[].kind` | `rss` `apple_top` `wikipedia_top` `anilist_anime` `anilist_manga` `hn_top` `narou_ranking` | 必ず |
| `overview.genres[].sources[].name` | 文字 | 必ず |
| `overview.genres[].sources[].sourceId` | 文字 | 必ず |
| `overview.lastCrawledAt` | ISO 8601 の時刻 (空あり) | 必ず |

1 件も無い時: 「まだ集めていません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

## 行う

### `trends.crawl`

今すぐ集め直す。source を書くと、そのサイトだけ。段は `write`。行う前に確かめる。使うパーツ: `crawl-now`、`ranking-list`

今の口: `POST /api/trend-crawler/refresh`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `source` | 文字 | 任意 | `{sourceId}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `result.failed` | 並び | 必ず |
| `result.ok` | 整数 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `この Tendentia は閲覧専用です (変更は本社の Tendentia で)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `公開 URL からは閲覧だけできます (変更はこの端末から)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `unknown source`: このサイトは、もうありません。
- `この Tendentia は巡回しません`: ここでは集めません。集めるのは、Tendentia を動かしている端末です。
- `trend crawl already running`: いま集めています。終わるまで待ってください。

今は終わるまで答えを待たせる。全部だと 3〜5 分かかる。答えには、新しい順位 (overview) も付く。
