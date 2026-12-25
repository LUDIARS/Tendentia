// 画面の操作をひととおり行い、見た目と、保存された結果を確かめる
import assert from 'node:assert/strict';
import { setTimeout as sleep } from 'node:timers/promises';
import { until } from './chrome.mjs';

const click = (page, selector) => page.run((wanted) => document.querySelector(wanted).click(), selector);
const count = (page, selector) => page.run((wanted) => document.querySelectorAll(wanted).length, selector);
const write = (page, selector, value) => page.run((wanted, text) => { document.querySelector(wanted).value = text; }, selector, value);
const has = (selector) => [(wanted) => document.querySelector(wanted) !== null, selector];
const says = (selector, text) => [(wanted, expected) => document.querySelector(wanted)?.textContent.includes(expected), selector, text];

/** ブロックと話題が枠からはみ出さず、同じ段で重ならず、字の入る大きさであること。 */
const layoutProblems = () => {
  const box = (element) => element.getBoundingClientRect();
  const outside = (inner, outer) => inner.left < outer.left - 1 || inner.top < outer.top - 1 || inner.right > outer.right + 1 || inner.bottom > outer.bottom + 1;
  const overlap = (a, b) => Math.min(a.right, b.right) - Math.max(a.left, b.left) > 0.5 && Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top) > 0.5;
  const problems = [];
  const check = (name, outer, elements) => {
    const boxes = elements.map(box);
    boxes.forEach((each, index) => {
      if (outside(each, outer)) problems.push(`${name} ${index} がはみ出す`);
      if (each.width < 20 || each.height < 20) problems.push(`${name} ${index} が小さすぎる`);
      if (boxes.slice(index + 1).some((other) => overlap(each, other))) problems.push(`${name} ${index} が重なる`);
    });
  };
  const map = document.querySelector('.tt-treemap');
  const blocks = [...map.querySelectorAll('.tt-block')];
  check('ブロック', box(map), blocks);
  for (const block of blocks) check('話題', box(block), [...block.querySelectorAll('.tt-word')]);
  if (document.documentElement.scrollWidth > window.innerWidth + 1) problems.push('横にはみ出す');
  return problems;
};

async function checkMap(page, api) {
  await until(page, 'マップ', ...has('.tt-word'));
  assert.deepEqual(await page.run(layoutProblems), []);
  const blocks = await count(page, '.tt-block');
  assert(blocks > 1);
  await click(page, '.tt-block-head');
  await until(page, '1 つのジャンルだけのマップ', () => document.querySelectorAll('.tt-block').length === 1);
  await click(page, '[data-do="all"]');
  await until(page, '全部のジャンル', (wanted) => document.querySelectorAll('.tt-block').length === wanted, blocks);

  await click(page, '[data-do="add"]');
  await until(page, '2 つめのマップ', () => document.querySelectorAll('.tm-map-tab').length === 2);
  await click(page, '[data-do="clear"]');
  await until(page, '何も選んでいない知らせ', ...says('#map .empty', 'ジャンルが選ばれていません'));
  await click(page, '[data-rename]');
  await until(page, '名前の入力欄', () => document.activeElement?.id === 'mapName');
  await write(page, '#mapName', '見本の名前');
  await page.press('Enter');
  await until(page, '新しい名前', ...says('.tm-map-tab.active', '見本の名前'));

  await write(page, '#mapKeywords', '猫、犬,猫');
  await click(page, '[data-save-keywords]');
  await until(page, '保存の知らせ', ...says('#mapStatus', '保存しました'));
  await page.run(() => {
    const select = document.querySelector('[data-weight="game"]');
    select.value = '3';
    select.dispatchEvent(new Event('change', { bubbles: true }));
  });
  await until(page, '興味の強さ', async () => (await (await fetch('/api/trend-crawler/interest')).json()).genreWeights.game === 3);
  const prefs = await api('interest');
  assert.deepEqual(prefs.keywords, ['猫', '犬']);
}

async function checkList(page) {
  await click(page, '[data-mode="list"]');
  await until(page, 'リスト', () => !document.getElementById('list').classList.contains('hidden') && document.querySelector('#list .tc-item'));
  assert(await page.run(() => document.getElementById('map').classList.contains('hidden')));
  const genres = await count(page, '.tc-genre');
  await click(page, '[data-list-genre="game"]');
  await until(page, 'ゲームだけのリスト', (all) => all > 1 && document.querySelectorAll('.tc-genre').length === 1, genres);
  const hidden = await count(page, '.tc-item.hidden');
  if (hidden > 0) {
    await click(page, '[data-more]');
    assert(await count(page, '.tc-item.hidden') < hidden);
  }
}

/** 起動してすぐは、解析の記録がまだ無いことも、もうあることもある。どちらでも失敗の表示にはならない。 */
async function checkOutlook(page) {
  await click(page, '[data-mode="outlook"]');
  await until(page, '見通し', () => document.querySelector('#outlook .to-view') || document.getElementById('outlook').textContent.includes('見通しはまだありません'));
  assert(await page.run(() => document.getElementById('list').classList.contains('hidden')));
  assert.equal(await count(page, '[data-research-job]:checked'), 0); // Grok と Claude は、はじめは全部「切」
  await write(page, '[data-research-cap="T-6"]', '0');
  await click(page, '[data-save-research]');
  await until(page, '直すところの知らせ', ...says('#researchStatus', '1 日の上限は 1〜50'));
  await write(page, '[data-research-cap="T-6"]', '4');
  await click(page, '[data-save-research]');
  await until(page, '保存の知らせ', ...says('#researchStatus', '保存しました'));
  assert.equal(await page.run(() => document.querySelector('[data-research-cap="T-6"]').value), '4');
  assert.equal(await page.run(() => document.getElementById('xEnabled').checked), false); // X も、はじめは「切」
  await write(page, '[data-x-amount="topicsPerDay"]', '21');
  await click(page, '[data-save-x]');
  await until(page, '量の範囲の知らせ', ...says('#xStatus', '0〜20 の整数'));
  await write(page, '[data-x-amount="topicsPerDay"]', '1');
  await click(page, '[data-save-x]');
  await until(page, 'X の設定の保存', ...says('#xStatus', '保存しました'));
  assert.equal(await page.run(() => document.querySelector('[data-x-amount="topicsPerDay"]').value), '1');
  await click(page, '[data-mode="list"]');
}

async function checkSettings(page, api) {
  await click(page, '#settingsPanel summary');
  await until(page, '設定', ...has('#settingsForm'));
  const before = await count(page, '[data-source-id]');
  await click(page, '[data-add-source]');
  await until(page, '足した行', (wanted) => document.querySelectorAll('[data-source-id]').length === wanted, before + 1);
  await write(page, '[data-source-id]:last-child [data-field="name"]', '');
  await click(page, '[data-save-settings]');
  await until(page, '直すところの知らせ', ...says('#settingsStatus', '名前を入力してください'));
  await write(page, '[data-source-id]:last-child [data-field="name"]', '足した見本');
  await write(page, '[data-setting="intervalHours"]', '9');
  await click(page, '[data-remove-source]');
  await click(page, '[data-save-settings]');
  await until(page, '保存の知らせ', ...says('#settingsStatus', '保存しました'));
  const saved = await api('config');
  assert.equal(saved.intervalHours, 9);
  assert.equal(saved.sources.length, before);
  assert.equal(saved.sources.at(-1).name, '足した見本');
}

/** 開き直しても、選んだ画面とマップが残る。話題を開くと、記録が 1 件増える。狭い画面でも崩れない。 */
async function checkReturn(page, url, clicks) {
  await page.goto(url);
  await until(page, '前に選んだリスト', () => document.querySelector('#list .tc-item') && !document.getElementById('list').classList.contains('hidden'));
  await click(page, '[data-mode="map"]');
  await until(page, '前に選んだマップ', ...says('.tm-map-tab.active', '見本の名前'));
  await click(page, '[data-do="all"]');
  await until(page, 'マップ', ...has('.tt-word'));
  const before = clicks();
  await page.run(() => {
    const topic = document.querySelector('.tt-word');
    topic.addEventListener('click', (event) => event.preventDefault(), { once: true }); // 外のサイトは開かない
    topic.click();
  });
  for (let attempt = 0; clicks() === before && attempt < 50; attempt += 1) await sleep(100);
  assert.equal(clicks(), before + 1);

  await page.resize({ width: 390, height: 800 });
  await until(page, '狭い画面のマップ', () => document.querySelector('.tt-treemap').offsetHeight > 0 && [...document.querySelectorAll('.tt-block')].every((block) => block.getBoundingClientRect().right <= 391));
  assert.deepEqual(await page.run(layoutProblems), []);
}

export async function runScenario(page, { url, api, clicks }) {
  await checkMap(page, api);
  await checkList(page);
  await checkOutlook(page);
  await checkSettings(page, api);
  await checkReturn(page, url, clicks);
  assert.deepEqual(page.problems, []);
}
