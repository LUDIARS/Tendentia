// Tendentia の画面の動き。部品の HTML は C++ (native/src/screens) が作り、ここは取って差し込み、操作を送るだけ
import { logIn, reasonOf, send } from './login.js';

const MODE_KEY = 'memoria.trendCrawler.mode'; // 端末ごとの好み。前からの名前のまま
const by = (id) => document.getElementById(id);
const textOf = (error) => (error instanceof Error ? error.message : String(error));
const say = (id, text) => { const place = by(id); if (place) place.textContent = text; };

/** C++ は値の要る style を書けないので、data-style で受け取って移す。 */
function put(place, html) {
  place.innerHTML = html;
  for (const element of place.querySelectorAll('[data-style]')) element.style.cssText = element.dataset.style;
}

const latest = {}; // 場所ごとの、最後に頼んだ番号。遅れて届いた古い部品で上書きしない
async function load(id, query = {}) {
  const place = by(id);
  const turn = latest[id] = (latest[id] ?? 0) + 1;
  try {
    const response = await fetch(`/screen/${id}?${new URLSearchParams(query)}`);
    const html = await response.text();
    if (turn !== latest[id]) return;
    if (!response.ok) throw new Error(reasonOf(html) || `HTTP ${response.status}`);
    put(place, html);
    if (id === 'list') say('status', response.headers.get('x-tendentia-busy') === '1' ? '巡回中…' : '');
  } catch (error) {
    if (turn !== latest[id]) return;
    place.innerHTML = '<div class="empty"></div>';
    place.firstChild.textContent = `読み込み失敗: ${textOf(error)}`;
  }
}

let listGenre = '';
const loadList = () => load('list', listGenre ? { genre: listGenre } : {});
const mapWidth = () => Math.round(by('map').parentElement.clientWidth); // 隠れている間は、マップの幅が 0 になる
async function loadMap(query = {}) {
  await load('map', { width: mapWidth(), ...query });
  by('mapName')?.focus();
}
const loadAll = () => Promise.all([load('account'), load('tendency'), loadMap(), loadList()]);

function showMode(mode) {
  by('map').classList.toggle('hidden', mode !== 'map');
  by('list').classList.toggle('hidden', mode !== 'list');
  by('outlook')?.classList.toggle('hidden', mode !== 'outlook');
  if (mode === 'outlook') void load('outlook');
  for (const button of document.querySelectorAll('[data-mode]')) button.classList.toggle('active', button.dataset.mode === mode);
}
function savedMode() {
  try {
    const mode = localStorage.getItem(MODE_KEY);
    return mode === 'list' || (mode === 'outlook' && by('outlook')) ? mode : 'map';
  } catch { return 'map'; }
}

async function savePrefs(change) {
  const prefs = JSON.parse(document.querySelector('[data-prefs]').dataset.prefs);
  say('mapStatus', '保存しています…');
  try {
    await send('PUT', '/api/trend-crawler/interest', change(prefs));
    await loadMap();
    say('mapStatus', '保存しました');
  } catch (error) {
    say('mapStatus', `保存失敗: ${textOf(error)}`);
  }
}
const keywordsIn = (text) => [...new Set(text.split(/[、,，\n]/).map((word) => word.trim()).filter(Boolean))].slice(0, 50);

async function refresh(source) {
  const button = by('refresh');
  button.disabled = true;
  button.textContent = '巡回中…';
  say('status', source ? 'このソースを取り直しています…' : '全ソースを巡回しています (同じサイトへは間隔を空けるので 3〜5 分かかります)…');
  try {
    const query = source ? `?${new URLSearchParams({ source })}` : '';
    const { result } = JSON.parse(await send('POST', `/api/trend-crawler/refresh${query}`, {}));
    await Promise.all([loadList(), loadMap()]);
    say('status', `${result.ok} ソースを取得${result.failed.length ? ` · ${result.failed.length} ソースは失敗` : ''}`);
  } catch (error) {
    say('status', `巡回失敗: ${textOf(error)}`);
  } finally {
    button.disabled = false;
    button.textContent = '今すぐ巡回';
  }
}

const valueOf = (input) => (input.type === 'checkbox' ? input.checked : input.type === 'number' ? Number(input.value) : input.value);
const valuesIn = (place, name) => Object.fromEntries([...place.querySelectorAll(`[data-${name}]`)].map((input) => [input.dataset[name], valueOf(input)]));
async function saveSettings() {
  const form = by('settingsForm');
  const sources = [...form.querySelectorAll('[data-source-id]')].map((row) => ({ id: row.dataset.sourceId, ...valuesIn(row, 'field') }));
  try {
    const saved = await send('PUT', '/screen/settings', {
      defaultsVersion: Number(form.dataset.defaultsVersion), ...valuesIn(form, 'setting'), sources,
    });
    put(by('settings'), saved);
    say('settingsStatus', '保存しました');
    await Promise.all([loadList(), loadMap()]);
  } catch (error) {
    say('settingsStatus', `保存失敗: ${textOf(error)}`);
  }
}
async function addSource() {
  try {
    const response = await fetch('/screen/settings/source');
    const row = await response.text();
    if (!response.ok) throw new Error(reasonOf(row));
    by('settingsSources').insertAdjacentHTML('beforeend', row);
  } catch (error) {
    say('settingsStatus', `追加失敗: ${textOf(error)}`);
  }
}

async function saveResearch() {
  const jobs = Object.fromEntries([...document.querySelectorAll('[data-research-job]')].map(({ checked, dataset }) => {
    const cap = document.querySelector(`[data-research-cap="${dataset.researchJob}"]`);
    return [dataset.researchJob, { enabled: checked, ...(cap && { dailyCap: Number(cap.value) }) }];
  }));
  const { writer, ...rest } = jobs;
  try {
    put(by('researchForm'), await send('PUT', '/screen/outlook/research', { jobs: rest, writer }));
    say('researchStatus', '保存しました');
  } catch (error) {
    say('researchStatus', `保存失敗: ${textOf(error)}`);
  }
}

async function saveX() {
  const cap = by('xCap').value;
  const amounts = [...document.querySelectorAll('[data-x-amount]')].map(({ dataset, value }) => [dataset.xAmount, Number(value)]);
  const settings = { enabled: by('xEnabled').checked, monthlyCapDollars: cap === '' ? null : Number(cap), ...Object.fromEntries(amounts) };
  try {
    put(by('xForm'), await send('PUT', '/screen/outlook/x', settings));
    say('xStatus', '保存しました');
  } catch (error) {
    say('xStatus', `保存失敗: ${textOf(error)}`);
  }
}

const leaving = new AbortController();
window.addEventListener('pagehide', () => leaving.abort());
async function changeAccount(button, task) {
  button.disabled = true;
  say('accountStatus', '処理しています…');
  try {
    await task();
    await loadAll();
  } catch (error) {
    say('accountStatus', textOf(error));
    button.disabled = false;
  }
}

const renameMap = () => loadMap({ do: 'rename', value: by('mapName').value });

/** 押された要素の data-* ごとの動き。先に書いたものから 1 つだけ動く。 */
const onClick = {
  do: ({ dataset }) => loadMap({ do: dataset.do, value: dataset.value ?? '' }),
  rename: () => loadMap({ renaming: 1 }),
  renameSave: renameMap,
  saveResearch,
  saveX,
  saveKeywords: () => savePrefs((prefs) => ({ ...prefs, keywords: keywordsIn(by('mapKeywords').value) })),
  listGenre: ({ dataset }) => { listGenre = dataset.listGenre; return loadList(); },
  more: (button) => {
    for (const row of button.parentElement.querySelectorAll('.hidden')) row.classList.remove('hidden');
    button.remove();
  },
  refresh: ({ dataset }) => refresh(dataset.refresh),
  mode: ({ dataset }) => {
    showMode(dataset.mode);
    try { localStorage.setItem(MODE_KEY, dataset.mode); } catch { /* 覚えられなくても切り替えは効く */ }
  },
  addSource,
  removeSource: (button) => button.closest('[data-source-id]').remove(),
  saveSettings,
  login: (button) => changeAccount(button, () => logIn(button.dataset.login, leaving.signal)),
  logout: (button) => changeAccount(button, () => send('POST', '/api/session/logout', {})),
};
document.addEventListener('click', (event) => {
  // 別のタブへ移っても送り切れるように、応答を待たない。記録できなくても表示は変えない
  const topic = event.target.closest('[data-click]')?.dataset.click;
  if (topic) send('POST', '/api/trend-crawler/click', JSON.parse(topic), { keepalive: true }).catch(() => {});
  const button = event.target.closest('button');
  const action = button && Object.keys(onClick).find((name) => name in button.dataset);
  if (action) void onClick[action](button);
});
document.addEventListener('change', ({ target }) => {
  const genre = target.dataset.weight;
  if (genre) void savePrefs((prefs) => ({ ...prefs, genreWeights: { ...prefs.genreWeights, [genre]: Number(target.value) } }));
});
document.addEventListener('keydown', ({ key, target, isComposing }) => {
  if (target.id !== 'mapName' || isComposing) return; // 変換を確かめる Enter では決めない
  if (key === 'Enter') void renameMap();
  if (key === 'Escape') void loadMap();
});
by('settingsPanel')?.addEventListener('toggle', () => { if (!by('settingsForm')) void load('settings'); });

let resized;
let lastWidth = mapWidth();
window.addEventListener('resize', () => {
  clearTimeout(resized);
  resized = setTimeout(() => {
    if (mapWidth() === lastWidth || by('mapName')) return;
    lastWidth = mapWidth();
    void loadMap();
  }, 200);
});

showMode(savedMode());
void loadAll();
