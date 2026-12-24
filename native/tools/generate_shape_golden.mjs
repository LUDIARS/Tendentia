// 設定と要求の形の確かめの見本を、Node 版 (zod) を実際に動かして作る。間違いの一覧まで同じかを、C++ のテストが比べる。
//   node native/tools/generate_shape_golden.mjs [zod の置き場所 (既定はこのリポジトリ)]
// 出力 (tests/trend/golden/shapes.json) はコミットする
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { nativeDir, openNodeEdition } from './node_edition.mjs';

const load = openNodeEdition(process.argv[2]);
const { trendCrawlerConfigSchema } = await load('config');
const { interestPrefsSchema, clickInputSchema } = await load('interest-store');

const source = (over) => ({ id: 'a', name: 'A', genre: 'youth', kind: 'rss', url: 'https://x.example/', enabled: true, ...over });
const config = (over) => ({ enabled: true, intervalHours: 3, itemsPerSource: 20, retentionDays: 30, sources: [source()], ...over });

const CASES = {
  config: [trendCrawlerConfigSchema, [
    null, {}, config(), config({ defaultsVersion: 5 }),
    config({ intervalHours: 1.5, itemsPerSource: 51, retentionDays: '30' }),
    config({ sources: [source({ id: ' b c ', name: ' ' }), source({ genre: 'none', kind: 3 })] }),
    config({ sources: [source(), source({ name: '' })] }),
    config({ sources: [source(), source()], intervalHours: 99 }),
    config({ sources: [
      source({ kind: 'apple_top' }), source({ id: 'n', kind: 'narou_ranking' }),
      source({ id: 'w', kind: 'wikipedia_top', url: 'https://en.m.wikipedia.org' }),
      source({ id: 'w2', kind: 'wikipedia_top', url: 'https://zh-yue.wikipedia.org' }),
    ] }),
    config({ sources: [source({ url: 'ftp://x.example/' })] }),
    config({ sources: [source({ name: '  前後の空白  ', url: ' HTTPS://X.example/a b ' })] }),
    config({ sources: Array.from({ length: 151 }, () => source()) }),
    config({ sources: {} }), config({ sources: [1] }),
    config({ sources: [source({ enabled: 'yes', url: 5 }), source()] }),
  ]],
  prefs: [interestPrefsSchema, [
    {}, [], { genreWeights: { youth: 1, general: 0.5 }, keywords: [' a ', 'a'] }, { genreWeights: { none: 9, youth: 5 } },
    { genreWeights: { none: 1, nope: 2 } }, { genreWeights: null, keywords: null }, { genreWeights: [1] }, { genreWeights: 'x' },
    { genreWeights: { youth: null, news: -1 } }, { keywords: ['', '   ', 'あ'.repeat(41), 3] }, { keywords: Array(51).fill('a') },
  ]],
  click: [clickInputSchema, [
    { key: 'a', genre: 'youth', sourceId: 's', title: 't', extra: 1 }, { key: 'a', genre: 'youth', sourceId: 's' },
    { key: '', genre: 'x', sourceId: 3, title: null }, null,
  ]],
};

const lines = Object.entries(CASES).flatMap(([kind, [schema, inputs]]) => inputs.map((input) => {
  const result = schema.safeParse(input);
  return JSON.stringify({ kind, input, ...(result.success ? { value: result.data } : { issues: result.error.issues, message: result.error.message }) });
}));
writeFileSync(join(nativeDir, 'tests', 'trend', 'golden', 'shapes.json'), `[\n${lines.join(',\n')}\n]\n`);
console.log(`${lines.length} cases`);
