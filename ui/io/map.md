# 話題の地図 (`map`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

24 のジャンルの「いま流行っている物」を、興味の度合いで並べます。

開く所: `#map`、メニューにある

必須パーツ:

- `trend-treemap`: 何が流行っているかを、ひと目で見ます。
- `map-topics`: 地図の話題を、字で読んで開きます。
- `map-genres`: 見たいジャンルだけに絞ります。

## 読む

### `access.get`

この端末と、この人にできる事。段は `read`。使うパーツ: `crawl-now`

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

ジャンルごと、サイトごとの順位。段は `read`。使うパーツ: `crawl-now`

今の口: `GET /api/trend-crawler/overview`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `busy` | 真偽 | 必ず |
| `overview.lastCrawledAt` | ISO 8601 の時刻 (空あり) | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.get`

名前を付けて残したマップと、開いているマップで出すジャンル。段は `read`。使うパーツ: `map-genres`、`map-tabs`、`map-topics`、`trend-treemap`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `GET /api/trend-crawler/maps`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canAdd` | 真偽 | 必ず |
| `canRemove` | 真偽 | 必ず |
| `genres` | 並び | 必ず |
| `genres[].chosen` | 真偽 | 必ず |
| `genres[].count` | 整数 | 必ず |
| `genres[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `genres[].label` | 文字 | 必ず |
| `genres[].weight` | 数 | 必ず |
| `maps` | 並び | 必ず |
| `maps[].name` | 文字 | 必ず |
| `maps[].number` | 整数 | 必ず |
| `maps[].open` | 真偽 | 必ず |

1 件も無い時: 「マップはありません。」、「出すジャンルが選ばれていません。「出すジャンルを選ぶ」で選んでください。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

### `trends.map`

話題を、興味の度合いの大きい順に。段は `read`。使うパーツ: `map-topics`、`trend-treemap`

今の口: `GET /api/trend-crawler/map`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `map.tiles` | 並び | 必ず |
| `map.tiles[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `map.tiles[].interest` | 数 | 必ず |
| `map.tiles[].key` | 文字 | 必ず |
| `map.tiles[].rank` | 整数 | 必ず |
| `map.tiles[].sourceName` | 文字 | 必ず |
| `map.tiles[].title` | 文字 | 必ず |
| `map.tiles[].url` | 文字 (空あり) | 必ず |

1 件も無い時: 「このジャンルの話題はありません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

ログインした人には、その人の好みで並べ替えて返す。

## 行う

### `trends.crawl`

今すぐ集め直す。source を書くと、そのサイトだけ。段は `write`。行う前に確かめる。使うパーツ: `crawl-now`

今の口: `POST /api/trend-crawler/refresh`

渡す物は無い。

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

### `maps.open`

ほかのマップを開く。段は `write`。使うパーツ: `map-tabs`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `POST /api/trend-crawler/maps/open`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `number` | 整数 | 必須 | `{number}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.rename`

開いているマップの名前を変える。段は `write`。使うパーツ: `map-tabs`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `PUT /api/trend-crawler/maps/name`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、20 文字まで | 必須 | 入力欄「マップの名前」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.remove`

マップを消す。最後の 1 つは消せない。段は `write`。行う前に確かめる。使うパーツ: `map-tabs`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `DELETE /api/trend-crawler/maps/{number}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `number` | 整数 | 必須 | `{number}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.add`

マップを足す。5 つまで。段は `write`。使うパーツ: `map-tabs`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `POST /api/trend-crawler/maps`

渡す物は無い。

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.choose-all`

開いているマップに、ジャンルを全部出すか、全部隠す。段は `write`。使うパーツ: `map-genres`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `PUT /api/trend-crawler/maps/genres`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `chosen` | 真偽 | 必須 | `true`、`false` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.choose`

開いているマップに、ジャンルを出すか隠す。段は `write`。使うパーツ: `map-genres`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `PUT /api/trend-crawler/maps/genres/{genre}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必須 | `{genre}` |
| `chosen` | 真偽 | 必須 | `true`、`false` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

### `maps.choose-only`

開いているマップに、そのジャンルだけを出す。段は `write`。使うパーツ: `map-genres`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `PUT /api/trend-crawler/maps/only`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必須 | `{genre}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。

## 移る先

`#interest`
