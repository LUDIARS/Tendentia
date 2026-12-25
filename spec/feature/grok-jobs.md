# Grok に頼む調べもの

> 所属ドメイン: `trend-analysis`

## 目的

話題の理由と背景を書くための材料を、Grok に X と公開の Web で調べてもらう。頼む先は同じ PC の Concordia の委託だけ。
数字 (件数、年代の偏り、母数、予測) は Grok に答えさせず、答えが来ても根拠にしない。Grok が止まっていても、巡回、数字、予測は動く。

## 仕事

| 番号 | 委託名 | 入力 | いつ |
|---|---|---|---|
| T-1 | `grok-trend-daily` | `from` `to` | 毎日 |
| T-2 | `grok-trend-audience-daily` | `from` `to` | 毎日 |
| T-3 | `grok-trend-calendar` | `from` `to` | 毎週 |
| T-4 | `grok-trend-profile-words` | なし | 毎月 |
| T-5 | `grok-trend-cause-samples` | `from` `to` `count` (1〜50) | 毎月 |
| T-6 | `grok-trend-context` | `topic` `from` `to` | 話題が動いたとき |
| T-7 | `grok-trend-population` | `topic` `genre` | 標本を取る話題ごと |
| T-8 | `grok-trend-miss-review` | `topic` `expected` `actual` `from` `to` | 予測が外れたとき |

どれにも `save_path` を付ける。指示の本文は Concordia が持つ。8 つとも、はじめは切にしておき、画面「見通し」で入れる。

## 頼み方

- `POST /v1/delegation/invoke` に `call_name`、`args`、`spawn` (true)、`cwd`、`request_key`、`triggered_by` だけを送る。ほかの欄は断られる。
- この口と、`GET /v1/knowledge-flow/runs/started`、`POST /v1/knowledge-flow/runs/complete` に、合言葉のヘッダー `x-concordia-tendentia-caller` を付ける。
- `request_key` は `tendentia:<番号>:<話題の id>:<日付>:<入力の要約>:<何回目か>`。話題の id が長いとき、英数字でないときは SHA-256 にする。
- `cwd` は委託だけが使うフォルダ。`save_path` はその中の、`request_key` から決まる名前の `.json`。
- 入力の文字列は、制御文字を空白にして 2,000 文字で切る。
- 同じ `request_key` を送り直しても Grok は起きず、最初の委託の今の状態が返る。10 秒おきに送って終わりを知る。起動の途中の 409 `request_in_progress` は、待って同じ印で送り直す。
- 送り直しの入力が違っても最初の委託が返るので、入力の要約 (SHA-256 の先頭 12 文字) を印に入れ、違うものを頼むときは必ず別の印にする。入力には、起動し直しても変わらない値だけを入れ、今の時刻は入れない。
- Tendentia が起動し直しても、同じ印で続きを受け取れる。

## 終わり方

| Concordia の状態 | すること |
|---|---|
| `completed` | `save_path` を読み、JSON のオブジェクトなら受け取って、ファイルを消す |
| `failed` / `spawn_failed` | 待たずに失敗とし、番号を変えて 1 回だけやり直す |
| 動き始めて 15 分 | 閉じてから、1 回だけやり直す。順番待ちの時間は数えない |
| 順番待ちが 3 時間 | 閉じて、あきらめる |
| 断られた (400、403、409 `request_key_in_use`) | やり直さない。理由の名前を画面に出す |
| 続けて 6 回届かない | あきらめる |

受け取った答えを使ってよいかは、仕事ごとの検査が決める ([答えの検査](trend-context.md#答えの検査))。検査を通るまで、画面にも DB にも入れない。

## 設定

| 変数 | 意味 |
|---|---|
| `CONCORDIA_URL` | Concordia の Origin。Excubitor の provides から届く。https か、この端末あての http だけ |
| `CONCORDIA_TENDENTIA_TOKEN` | Tendentia からの要求だと示す合言葉 (32 文字以上)。Concordia と同じ値を Vault から受け取る |

どちらかが無いか形が違うときは、Grok の仕事だけを止め、理由を画面に出す。サービスは起動する。

## 制約

- 合言葉をログ、画面、エラーに出さない。http で送るのはこの端末あてだけ。
- 公開の画面や、ほかの人の操作からは Grok を起こさない。collector だけが起こす。
- 別の契約や鍵へ自動で切り替えない。
- 投稿の本文、アカウント名、投稿の URL を保存しない。
- だれが Grok を起こすかは差し替えられる (`GrokJobLauncher`)。
