# シーンごとの IN/OUT

<!-- node ui/tools/build.mjs が作る。手で直さない -->

シーンが、どの操作に何を渡し、答えのどの欄を使うか。宣言と操作の形から作る。同じ名前の `.json` は機械が読む物、`.md` は人が読む物で、中身は同じ。

| シーン | 題 | 読む | 行う | まだ口が無い物 |
|---|---|---|---|---|
| [`audience`](audience.md) | 年代と人の数 | 1 | 0 | 1 |
| [`interest`](interest.md) | 興味 | 3 | 2 | 3 |
| [`map`](map.md) | 話題の地図 | 4 | 8 | 8 |
| [`my-trend`](my-trend.md) | 自分の傾向 | 3 | 1 |  |
| [`outlook`](outlook.md) | 見通し | 1 | 0 | 1 |
| [`outlook-scores`](outlook-scores.md) | 見込みの当たり方 | 1 | 0 | 1 |
| [`outlook-topic`](outlook-topic.md) | 話題 1 つの見通し | 1 | 0 | 1 |
| [`ranking`](ranking.md) | 順位 | 2 | 1 |  |
| [`research`](research.md) | AI に頼む仕事 | 1 | 1 | 2 |
| [`source`](source.md) | 集めるサイト 1 つ | 2 | 2 | 2 |
| [`source-new`](source-new.md) | サイトを足す | 1 | 1 | 1 |
| [`sources`](sources.md) | 集めるサイト | 2 | 1 |  |
| [`x-settings`](x-settings.md) | X から取る量 | 1 | 1 | 2 |
