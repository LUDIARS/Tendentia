// 見比べで流す要求。外のサイトへ取りに行くもの (巡回) は入れない
import { seededConfig } from './seed.mjs';

export const PUBLIC_ORIGIN = 'https://tendentia.example.com';
const PUBLIC_HOST = 'tendentia.example.com';
const API = '/api/trend-crawler';
const JSON_TYPE = { 'content-type': 'application/json' };

const get = (path, headers = {}) => ({ method: 'GET', path, headers });
const write = (method, path, body, headers = {}) =>
  ({ method, path, body: typeof body === 'string' ? body : JSON.stringify(body), headers: { ...JSON_TYPE, ...headers } });

// 画面 (/ と /screen/*) は作り直したので比べない。native/browser/ が、本物の Chrome で確かめる
const reads = [
  '/health', '/api/unknown', '/api/session', `${API}`, `${API}/unknown`,
  '/api/sync/export', '/api/sync/export?after=20', '/api/sync/export?after=-1', '/api/sync/export?after=x', '/api/sync/export?after=',
  ...['access', 'tendency', 'config', 'overview', 'map', 'interest'].map((name) => `${API}/${name}`),
];
const clickOf = (extra = {}) => ({ key: '見本まつり', genre: 'game', sourceId: 'game-a', title: '見本まつり', ...extra });
const configOf = (extra) => ({ ...seededConfig(), ...extra });
const session = { cookie: 'td_session=unknown' };

/** この端末から。最後の読み取りで、書いた結果が一覧とマップに出るかも比べる。 */
export const LOCAL = [
  ...reads.map((path) => get(path)),
  { method: 'HEAD', path: '/health', headers: {} },
  { method: 'HEAD', path: `${API}/overview`, headers: {} },
  get('/api/session', session),
  get(`${API}/map`, { origin: 'https://evil.example' }),
  write('POST', '/unknown', {}),
  write('POST', `${API}/unknown`, {}),
  write('DELETE', `${API}/config`, {}),
  write('POST', `${API}/refresh?source=no-such-source`, {}),
  write('PUT', `${API}/config`, '{'),
  write('PUT', `${API}/config`, []),
  write('PUT', `${API}/config`, configOf({ intervalHours: 0, sources: [{ id: '', kind: 'x' }] })),
  write('PUT', `${API}/config`, configOf({ intervalHours: 6, itemsPerSource: 5 })),
  write('PUT', `${API}/interest`, { genreWeights: { game: 9, nope: 1 }, keywords: [1] }),
  write('PUT', `${API}/interest`, { genreWeights: { game: 3, music: 0 }, keywords: ['サンプル', ' サンプル ', '見本'] }),
  write('POST', `${API}/click`, clickOf({ key: '' })),
  write('POST', `${API}/click`, clickOf()),
  write('POST', `${API}/click`, clickOf({ genre: 'anime', title: undefined })),
  ...reads.map((path) => get(path)),
];

/** 公開の URL から。Access を付けていないので、閲覧だけ通る。 */
export const PUBLIC = [
  ...reads.map((path) => get(path)),
  write('PUT', `${API}/config`, configOf({})),
  write('POST', `${API}/refresh`, {}),
  write('POST', `${API}/click`, clickOf(), { origin: PUBLIC_ORIGIN }),
  write('POST', `${API}/click`, clickOf(), { origin: 'https://evil.example' }),
  write('PUT', `${API}/interest`, {}, {}),
  write('POST', '/api/session/logout', {}, { origin: PUBLIC_ORIGIN }),
  write('POST', '/api/session/logout', {}),
  write('POST', '/api/session/login/start', {}, { origin: PUBLIC_ORIGIN }),
  write('POST', '/api/session/login/complete', {}, { origin: PUBLIC_ORIGIN }),
  write('POST', '/api/session/login/cancel', {}, { origin: PUBLIC_ORIGIN }),
  write('POST', '/api/session/login/cancel', { nonce: 'n'.repeat(43) }, { origin: PUBLIC_ORIGIN }),
  write('POST', '/api/session/unknown', {}, { origin: PUBLIC_ORIGIN }),
].map((request) => ({ ...request, headers: { ...request.headers, host: PUBLIC_HOST } }));

/** 知らない名前で来た要求 (DNS rebinding)。/health のほかは断る。 */
export const UNKNOWN_HOST = ['/health', '/', `${API}/overview`].map((path) => get(path, { host: 'rebind.example' }));
