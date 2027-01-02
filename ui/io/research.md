# AI に頼む仕事 (`research`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#research`。Tendentia 自身の画面でだけ開ける

必須パーツ:

- `research-jobs`: AI の枠を使いすぎないように、仕事を入れるか切ります。

## 読む

### `research.get`

Grok と Claude に頼む仕事の入切と、最近の結果。段は `read`。使うパーツ: `research-jobs`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_outlook)。 想定する口: `GET /api/trend-crawler/research`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `grokProblem` | 文字 (空あり) | 必ず |
| `grokStopped` | 真偽 | 必ず |
| `jobs[].dailyCap` | 整数 | 必ず |
| `jobs[].enabled` | 真偽 | 必ず |
| `jobs[].job` | 文字 | 必ず |
| `jobs[].label` | 文字 | 必ず |
| `jobs[].scheduled` | 真偽 | 必ず |
| `recent[].dropped` | 整数 | 必ず |
| `recent[].finishedOn` | 文字 | 必ず |
| `recent[].id` | 文字 | 必ず |
| `recent[].kept` | 整数 | 必ず |
| `recent[].label` | 文字 | 必ず |
| `recent[].ok` | 真偽 | 必ず |
| `recent[].reason` | 文字 (空あり) | 必ず |
| `writerStopped` | 真偽 | 必ず |

1 件も無い時: 「まだ動いていません。」

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。

## 行う

### `research.set-job`

仕事 1 つを入れるか切り、1 日の上限を決める。段は `human`。行う前に確かめる。使うパーツ: `research-jobs`

**Tendentia (C++) に、まだ口が無い。** 今の口 (`PUT /screen/outlook/research`) は全部をまとめて受け、答えは HTML でだけ返す。 想定する口: `PUT /api/trend-crawler/research/jobs/{job}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `enabled` | 真偽 | 必須 | 入力欄「この仕事を頼む」 |
| `dailyCap` | 整数 | 任意 | 入力欄「1 日の上限 (件)」 |
| `job` | 文字 | 必須 | `{job}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `別のサイトからの要求は受け付けません`: Tendentia の画面から行ってください。
- `この Tendentia は閲覧専用です (変更は本社の Tendentia で)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `公開 URL からは閲覧だけできます (変更はこの端末から)`: ここは見るだけです。変えるのは、Tendentia を動かしている端末から行ってください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。
- `1 日の上限は 1〜50 の整数で入力してください`: 1 日の上限は 1〜50 の整数で入力してください。

入れた仕事は、契約している AI の枠を使って自動で動く。

## 移る先

`#audience`、`#outlook`、`#outlook-scores`、`#research`、`#x-settings`
