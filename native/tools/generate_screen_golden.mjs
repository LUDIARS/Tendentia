// マップの割り付けと、保存したマップの操作の見本を、Node 版の画面 (web/src) を実際に動かして作る。
//   node native/tools/generate_screen_golden.mjs      (Node 24 以上。npm の部品は使わない)
// 出力 (tests/screens/golden/map.json) はコミットする
import { mkdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { GENRE_HUES, GENRE_LABELS } from '../../web/src/genres.ts';
import * as presets from '../../web/src/map-presets.ts';
import { renderTreemap } from '../../web/src/trend-treemap-view.ts';
import { nativeDir } from './node_edition.mjs';

const genres = Object.keys(GENRE_LABELS);
const views = genres.map((genre) => ({ genre, label: GENRE_LABELS[genre] }));

/** 毎回同じ、かたよりのある作り話のタイル。 */
function makeTiles(count, seed) {
  let state = seed;
  const next = () => { state = (state * 48_271) % 2_147_483_647; return state / 2_147_483_647; };
  return Array.from({ length: count }, (_, index) => ({
    key: `k${index}`, title: `話題 ${index}`, url: index % 5 ? `https://example.com/${index}` : null, sourceName: '見本',
    genre: genres[Math.floor(next() ** 2 * genres.length)], rank: 1 + Math.floor(next() * 8), interest: Math.round(next() ** 0.5 * 1000) / 1000,
  }));
}

/** 画面の部品だけを真似て、Node 版の描画が書いた位置と大きさを取り出す。 */
function treemapOf(tiles, chosen, width) {
  const container = { clientWidth: width, style: {}, innerHTML: '', querySelectorAll: () => [] };
  renderTreemap(container, tiles, chosen, { onOpen() {}, onSelectGenre() {} });
  return {
    height: container.style.height,
    styles: [...container.innerHTML.matchAll(/ style="([^"]+)"/g)].map(([, style]) => style),
    more: [...container.innerHTML.matchAll(/<span class="tt-more">([^<]+)</g)].map(([, text]) => text),
  };
}
const maps = [[300, 7, genres, 1180], [300, 7, genres, 360], [60, 11, genres, 800], [300, 7, ['general'], 900], [40, 3, ['news', 'ai', 'game'], 500], [3, 5, genres, 280]]
  .map(([count, seed, chosen, width]) => {
    const tiles = makeTiles(count, seed);
    return { tiles, chosen, width, expected: treemapOf(tiles, views.filter(({ genre }) => chosen.includes(genre)), width) };
  });

const ACTIONS = {
  toggle: (state, genre) => presets.toggleGenre(state, genre, genres),
  focus: presets.focusGenre,
  all: presets.selectAll,
  clear: presets.clearGenres,
  open: (state, index) => presets.switchMap(state, Number(index)),
  remove: (state, index) => presets.removeMap(state, Number(index)),
  add: presets.addMap,
  rename: (state, name) => presets.renameMap(state, state.active, name),
};
const steps = [
  ['toggle', 'game'], ['toggle', 'music'], ['toggle', 'game'], ['toggle', 'music'], ['clear', ''], ['toggle', 'ai'], ['add', ''], ['focus', 'music'],
  ['focus', 'music'], ['focus', 'book'], ['rename', '  ゲームとAI  '], ['rename', '   '], ['rename', 'あ'.repeat(40)], ['rename', `${'x'.repeat(18)}🐈`],
  ['add', ''], ['add', ''], ['add', ''], ['add', ''], ['open', '1'], ['remove', '0'], ['open', '9'], ['remove', '9'], ['add', ''], ['remove', '4'],
  ['open', '3'], ['remove', '1'], ['remove', '0'], ['remove', '0'], ['remove', '0'], ['all', ''],
];
let state = presets.defaultPresets();
const changes = steps.map(([action, value]) => {
  state = ACTIONS[action](state, value);
  return { action, value, expected: presets.serializePresets(state) };
});
const cookies = [
  '', '{broken', '[]', '{"maps":[]}', '{"active":1,"maps":[{"name":"a","genres":"all"},{"name":" b ","genres":["ai","nope","ai",3]}]}',
  '{"active":9,"maps":[{"name":"","genres":["tech","unknown","tech"]},{},{"name":3,"genres":[]},null,{"genres":"x"},{"name":"6"}]}',
  '{"active":1.5,"maps":[{"name":"a","genres":[]}]}', '{"active":"1","maps":[{"name":"a"},{"name":"b"}]}',
].map((written) => ({ written, expected: presets.serializePresets(presets.parsePresets(written, genres)) }));

const folder = join(nativeDir, 'tests', 'screens', 'golden');
mkdirSync(folder, { recursive: true });
writeFileSync(join(folder, 'map.json'), `${JSON.stringify({ hues: GENRE_HUES, maps, changes, cookies })}\n`);
