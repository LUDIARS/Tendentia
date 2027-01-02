# 話題 1 つの見通し (`outlook-topic`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#outlook-topic`。Tendentia 自身の画面でだけ開ける

受け取る値 (`#outlook-topic?名前=値`): `key`

必須パーツ:

- `topic-outlook`: 残る見込みと値の動きを、元にした件数と一緒に見ます。
- `topic-cause`: なぜ広がったかの手がかりを読みます。
- `topic-people`: どんな人に届いているかを見ます。

## 読む

### `outlook.topic`

話題 1 つの見込みと、値の動き、訳の手がかり、届く人。段は `read`。使うパーツ: `topic-cause`、`topic-outlook`、`topic-people`

**Tendentia (C++) に、まだ口が無い。** 今は HTML でだけ返す (`native/src/app/screen_api.cpp` の get_outlook)。 想定する口: `GET /api/trend-crawler/outlook/topics/{key}`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `key` | 文字 | 必須 | `{$props.key}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `topic` | 組 (空あり) | 必ず |
| `topic.ageLabel` | 文字 | 無い時がある |
| `topic.amounts` | 並び | 無い時がある |
| `topic.amounts[].direction` | `rising` `peak` `flat` `falling` (空あり) | 無い時がある |
| `topic.amounts[].last` | 文字 | 無い時がある |
| `topic.amounts[].sourceId` | 文字 | 無い時がある |
| `topic.amounts[].sourceName` | 文字 | 無い時がある |
| `topic.amounts[].tomorrow` | 組 (空あり) | 無い時がある |
| `topic.amounts[].tomorrow.high` | 文字 | 無い時がある |
| `topic.amounts[].tomorrow.low` | 文字 | 無い時がある |
| `topic.cause` | 組 (空あり) | 無い時がある |
| `topic.cause.evidence` | 並び | 無い時がある |
| `topic.cause.evidence[].at` | ISO 8601 の時刻 | 無い時がある |
| `topic.cause.evidence[].fromGrok` | 真偽 | 無い時がある |
| `topic.cause.evidence[].number` | 整数 | 無い時がある |
| `topic.cause.evidence[].siteName` | 文字 | 無い時がある |
| `topic.cause.evidence[].text` | 文字 | 無い時がある |
| `topic.cause.notes` | 並び | 無い時がある |
| `topic.cause.notes[].evidence` | 整数の並び | 無い時がある |
| `topic.cause.notes[].text` | 文字 | 無い時がある |
| `topic.cause.related` | 文字の並び | 無い時がある |
| `topic.cause.seenBefore` | 文字 (空あり) | 無い時がある |
| `topic.cause.startKnown` | 真偽 | 無い時がある |
| `topic.cause.startedAt` | ISO 8601 の時刻 | 無い時がある |
| `topic.cause.triggers` | 並び | 無い時がある |
| `topic.cause.triggers[].label` | 文字 | 無い時がある |
| `topic.cause.triggers[].siteCount` | 整数 | 無い時がある |
| `topic.genreLabel` | 文字 | 無い時がある |
| `topic.momentumLabel` | 文字 | 無い時がある |
| `topic.population` | 並び | 無い時がある |
| `topic.population[].number` | 整数 | 無い時がある |
| `topic.population[].text` | 文字 | 無い時がある |
| `topic.reach` | 組 (空あり) | 無い時がある |
| `topic.reach.confidence` | `high` `middle` `low` | 無い時がある |
| `topic.reach.high` | 文字 | 無い時がある |
| `topic.reach.hobbyLabel` | 文字 | 無い時がある |
| `topic.reach.low` | 文字 | 無い時がある |
| `topic.reach.people` | 文字 | 無い時がある |
| `topic.siteCount` | 整数 | 無い時がある |
| `topic.stay.day1.basis` | 文字 | 無い時がある |
| `topic.stay.day1.highPercent` | 整数 | 無い時がある |
| `topic.stay.day1.lowPercent` | 整数 | 無い時がある |
| `topic.stay.day1.percent` | 整数 | 無い時がある |
| `topic.stay.day1.sampleCount` | 整数 | 無い時がある |
| `topic.stay.day3.basis` | 文字 | 無い時がある |
| `topic.stay.day3.highPercent` | 整数 | 無い時がある |
| `topic.stay.day3.lowPercent` | 整数 | 無い時がある |
| `topic.stay.day3.percent` | 整数 | 無い時がある |
| `topic.stay.day3.sampleCount` | 整数 | 無い時がある |
| `topic.stay.day7.basis` | 文字 | 無い時がある |
| `topic.stay.day7.highPercent` | 整数 | 無い時がある |
| `topic.stay.day7.lowPercent` | 整数 | 無い時がある |
| `topic.stay.day7.percent` | 整数 | 無い時がある |
| `topic.stay.day7.sampleCount` | 整数 | 無い時がある |
| `topic.title` | 文字 | 無い時がある |
| `topic.x` | 組 (空あり) | 無い時がある |
| `topic.x.ageShortage` | 文字 (空あり) | 無い時がある |
| `topic.x.ages` | 並び | 無い時がある |
| `topic.x.ages[].band` | `teens` `twenties` `thirties` `forties` `fifties` `sixties` `seventies` | 無い時がある |
| `topic.x.ages[].highPercent` | 整数 | 無い時がある |
| `topic.x.ages[].lift.high` | 数 | 無い時がある |
| `topic.x.ages[].lift.low` | 数 | 無い時がある |
| `topic.x.ages[].lift.value` | 数 | 無い時がある |
| `topic.x.ages[].lowPercent` | 整数 | 無い時がある |
| `topic.x.ages[].percent` | 整数 | 無い時がある |
| `topic.x.counts` | 組 (空あり) | 無い時がある |
| `topic.x.counts.dayBefore` | 整数 | 無い時がある |
| `topic.x.counts.lastDay` | 整数 | 無い時がある |
| `topic.x.groups` | 並び | 無い時がある |
| `topic.x.groups[].label` | 文字 | 無い時がある |
| `topic.x.groups[].lift.high` | 数 | 無い時がある |
| `topic.x.groups[].lift.low` | 数 | 無い時がある |
| `topic.x.groups[].lift.value` | 数 | 無い時がある |
| `topic.x.sampledPeople` | 整数 | 無い時がある |
| `topic.x.speaking` | 組 (空あり) | 無い時がある |
| `topic.x.speaking.high` | 文字 | 無い時がある |
| `topic.x.speaking.low` | 文字 | 無い時がある |
| `topic.x.speakingShortage` | 文字 (空あり) | 無い時がある |

断り:

- `この端末か公開 URL からだけ開けます`: この開き方では使えません。いつもの URL から開いてください。
- `Cloudflare Access のログインが必要です`: ページを読み直して、入口のログインをしてください。
- `見通しは、本社の Tendentia を動かす端末だけで見られます`: 見通しは、Tendentia を動かしている端末だけで見られます。
- `not found`: この話題は、もうありません。

人数と値は、推定の幅より細かく見せないように、サービスの側で丸めた文で返す。

## 移る先

`#outlook`
