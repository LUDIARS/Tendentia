# 興味 (`interest`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

地図の広さに効きます。ログインした人は自分の分を、動かしている端末では、みんなの初めの値を変えます。

開く所: `#interest`

必須パーツ:

- `interest-form`: 見たいジャンルを大きく、見たくないジャンルを小さくします。
- `interest-words`: 気になる言葉の話題を大きくします。

## 読む

### `access.get`

この端末と、この人にできる事。段は `read`。使うパーツ: `interest-form`、`interest-words`

今の口: `GET /api/trend-crawler/access`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canPersonalize` | 真偽 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

### `maps.get`

名前を付けて残したマップと、開いているマップで出すジャンル。段は `read`。使うパーツ: `interest-form`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_map。選び方はブラウザの Cookie `td_maps` にあり、`?do=` で変える)。 想定する口: `GET /api/trend-crawler/maps`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `genres[].count` | 整数 | 必ず |
| `genres[].genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必ず |
| `genres[].label` | 文字 | 必ず |
| `genres[].weight` | 数 | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

### `interest.get`

ジャンルごとの興味と、気になる言葉。段は `read`。使うパーツ: `interest-words`

今の口: `GET /api/trend-crawler/interest`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `keywords` | 文字の並び | 必ず |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。

## 行う

### `interest.set-genre`

ジャンル 1 つの興味を変える。段は `write`。使うパーツ: `interest-form`

**Tendentia (C++) に、まだ口が無い。** 今の口 (`PUT /api/trend-crawler/interest`) は全部をまとめて受け、画面が元の組に 1 つを混ぜて送っている (`web/app.js` の savePrefs)。 想定する口: `PUT /api/trend-crawler/interest/genres/{genre}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `genre` | `general` `youth` `news` `stock` `tech` `ai` `gadget` `game` `anime` `manga` `novel` `book` `music` `celebrity` `entertainment` `fashion` `drink` `packaged_food` `food` `restaurant` `meme` `app` `life` `global` | 必須 | 入力欄「ジャンル」 |
| `weight` | `0` `0.5` `1` `2` `3` | 必須 | 入力欄「興味」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `invalid interest prefs`: 言葉は 50 個まで、1 つ 40 文字までにしてください。
- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `ログインすると自分の好みを記録できます`: ログインすると自分の好みを記録できます。
- `同じサイトの JSON 要求だけを受け付けます`: Tendentia の画面から行ってください。

### `interest.set-words`

気になる言葉を置き換える。段は `write`。使うパーツ: `interest-words`

**Tendentia (C++) に、まだ口が無い。** 今の口は言葉の並びを受け、読点で分けるのは画面がしている (`web/app.js` の keywordsIn)。1 つの文を受けて、サービスの側で分ける。50 個まで、1 つ 40 文字まで。 想定する口: `PUT /api/trend-crawler/interest/keywords`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `words` | 文字、800 文字まで | 必須 | 入力欄「気になる言葉」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `invalid interest prefs`: 言葉は 50 個まで、1 つ 40 文字までにしてください。
- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `ログインをやり直してください`: ログインをやり直してください。
- `本人の操作を確認できません。ログインをやり直してください`: 本人だと確かめられませんでした。ログインをやり直してください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `ログインすると自分の好みを記録できます`: ログインすると自分の好みを記録できます。
- `同じサイトの JSON 要求だけを受け付けます`: Tendentia の画面から行ってください。

## 移る先

`#map`
