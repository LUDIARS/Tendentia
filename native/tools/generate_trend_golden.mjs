// 計算と保存の見本を、Node 版 (src/trend) を実際に動かして作る。C++ のテストが同じ入力から同じ答えを出すかを比べる。
//   node native/tools/generate_trend_golden.mjs [zod の置き場所 (既定はこのリポジトリ)]
// 出力 (tests/trend_store/golden/trend.json) はコミットする。中身は全部作り話で、実在の話題や人は入れない
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { nativeDir, openNodeEdition } from './node_edition.mjs';

const load = openNodeEdition(process.argv[2]);
const [{ trendKey }, { ensureTrendCrawlerSchema }, store, configStore, interestStore, personal, { buildTrendOverview }, { buildTrendMap }] = await Promise.all(
  ['movement', 'schema', 'store', 'config', 'interest-store', 'personal-store', 'overview', 'map'].map(load));

// better-sqlite3 の transaction だけを補う (SQL は同じ SQLite が実行する)
class Database extends DatabaseSync {
  transaction(run) {
    return (...args) => {
      this.exec('BEGIN');
      try {
        const result = run(...args);
        this.exec('COMMIT');
        return result;
      } catch (error) {
        this.exec('ROLLBACK');
        throw error;
      }
    };
  }
}

// 種の決まった乱数 (mulberry32)。いつ作っても同じ見本になる
function makeRandom(seed) {
  let state = seed;
  return () => {
    state = (state + 0x6d2b79f5) | 0;
    let mixed = Math.imul(state ^ (state >>> 15), 1 | state);
    mixed = (mixed + Math.imul(mixed ^ (mixed >>> 7), 61 | mixed)) ^ mixed;
    return ((mixed ^ (mixed >>> 14)) >>> 0) / 4294967296;
  };
}
const random = makeRandom(20261224);
const pick = (list) => list[Math.floor(random() * list.length)];

const NOW = new Date('2026-10-14T09:00:00.000Z');
const HOUR_MS = 3_600_000;
const at = (hoursAgo) => new Date(NOW.getTime() - hoursAgo * HOUR_MS).toISOString();

const WORDS = ['架空の新作', 'ＡＩ エージェント', 'ai-エージェント', '見本まつり', 'Sample Game 2', 'ｻﾝﾌﾟﾙ', 'サンプル', 'メロい（仮）', '🎮 テスト配信', '🎮', 'Ⅳ巻', '㍿見本', 'Z', '株価 1,234.5円↑', 'İstanbul ﬁlm', 'ÅNGSTRÖM', 'が', 'が', '　空白　だらけ　', '!!!', '名前・その②', 'ß と SS'];
const titleOf = () => (random() < 0.2 ? pick(WORDS) : `${pick(WORDS)} ${pick(WORDS)}`);

const SOURCES = [
  ['general-a', 'general', 'wikipedia_top', 'https://ja.wikipedia.org'],
  ['general-b', 'general', 'rss', 'https://one.example/feed?geo=JP'],
  ['news-a', 'news', 'rss', 'https://one.example/news.rss'],
  ['tech-a', 'tech', 'hn_top', 'https://two.example'],
  ['game-a', 'game', 'rss', 'https://日本語.example/game'],
  ['off', 'music', 'rss', 'https://off.example/'],
  ['never', 'novel', 'narou_ranking', 'https://api.syosetu.com/novelapi/api/?order=dailypoint'],
].map(([id, genre, kind, url]) => ({ id, name: `見本 ${id}`, genre, kind, url, enabled: id !== 'off' }));
const config = { defaultsVersion: 4, enabled: true, intervalHours: 3, itemsPerSource: 12, retentionDays: 30, sources: SOURCES };

// 前の回の並びを少し崩したものを次の回にする (上がる、下がる、同じ、新しい、のどれも出るように)
const LISTED = 12;
const lineups = new Map(SOURCES.map(({ id }) => [id, Array.from({ length: LISTED }, titleOf)]));
function nextLineup(id) {
  const titles = lineups.get(id).map((title, index) => ({ title, place: index + random() * 6 })).sort((a, b) => a.place - b.place).map(({ title }) => title);
  if (random() < 0.7) titles[Math.floor(random() * LISTED)] = titleOf();
  lineups.set(id, titles);
  return titles;
}

const snapshots = [];
for (const hoursAgo of [30, 6, 3, 0]) {
  for (const { id, genre } of SOURCES.slice(0, 6)) {
    if (hoursAgo === 30 && id === 'tech-a') continue;
    const failed = (hoursAgo === 0 && id === 'news-a') || (hoursAgo === 3 && id === 'general-b');
    const items = nextLineup(id).map((title, index) => ({
      rank: index + 1, title, subtitle: random() < 0.3 ? '見本の作者' : null,
      url: random() < 0.8 ? `https://item.example/${snapshots.length}/${index}` : null, metric: random() < 0.5 ? `${index * 100}+ 検索` : null,
    }));
    snapshots.push({ sourceId: id, genre, fetchedAt: at(hoursAgo), ok: !failed, error: failed ? 'HTTP 429' : null, items });
  }
}

const GENRES = ['general', 'news', 'tech', 'game', 'music', 'ai'];
const clicks = Array.from({ length: 60 }, (_, index) => {
  const title = pick(WORDS);
  return { user: index % 3 === 0 ? null : `user-${index % 2}`, key: trendKey(title) || '記号', genre: pick(GENRES), sourceId: 'general-a',
    title: random() < 0.8 ? title : undefined, at: at(Math.floor(random() * 24 * 100)) };
});
const sitePrefs = { genreWeights: { tech: 2, music: 0, game: 0.5 }, keywords: ['サンプル', 'ai', 'サンプル', '…'] };
const userPrefs = { genreWeights: { game: 3 }, keywords: ['見本'] };

const db = new Database(':memory:');
db.exec('CREATE TABLE app_settings (key TEXT PRIMARY KEY, value TEXT)');
ensureTrendCrawlerSchema(db);
configStore.setTrendCrawlerConfig(db, config);
interestStore.setInterestPrefs(db, sitePrefs);
personal.setUserPrefs(db, 'user-1', userPrefs, NOW);
for (const snapshot of snapshots) store.recordSnapshot(db, snapshot);
for (const { user, at: clickedAt, ...click } of clicks) {
  if (user) personal.recordUserClick(db, user, click, new Date(clickedAt));
  else interestStore.recordClick(db, click, new Date(clickedAt));
}

const overview = buildTrendOverview(db, configStore.getTrendCrawlerConfig(db));
const keyTitles = [...WORDS, '𠮷野家'.repeat(60), 'a'.repeat(199) + '😀', 'ﷺ', '①②③', '½', '𝒜𝓑', '한글', 'é\u0301', '\u200bzero\u00adwidth', '＃タグ_1', '〜~∼', 'ー−‐', '👨‍👩‍👧', '🇯🇵', '٣٤', 'Ǆ', 'ẞ'];
const golden = {
  now: NOW.toISOString(), config, sitePrefs, userPrefs, snapshots, clicks,
  keys: keyTitles.map((title) => [title, trendKey(title)]).filter(([, key]) => key.isWellFormed()),
  expected: {
    settings: db.prepare('SELECT key, value FROM app_settings ORDER BY key').all(),
    overview,
    siteMap: buildTrendMap(overview, interestStore.getInterestPrefs(db), interestStore.clickStats(db, NOW)),
    userMap: buildTrendMap(overview, personal.getUserPrefs(db, 'user-1'), personal.userClickStats(db, 'user-1', NOW)),
    tendencies: ['user-0', 'user-1', 'nobody'].map((user) => personal.userTendency(db, user, NOW)),
    defaults: configStore.DEFAULT_TREND_CRAWLER_CONFIG,
    upgraded: configStore.withNewDefaultSources({ ...config, defaultsVersion: 2 }),
  },
};
writeFileSync(join(nativeDir, 'tests', 'trend_store', 'golden', 'trend.json'), `${JSON.stringify(golden, null, 1)}\n`);
console.log(`crossHits ${overview.crossHits.length}, tiles ${golden.expected.siteMap.tiles.length}, keys ${golden.keys.length}`);
