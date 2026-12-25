// 見比べに使う DB を作る。中身は tests/ の見本と同じ作り話
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { repoDir } from './editions.mjs';

const golden = () => JSON.parse(readFileSync(join(repoDir, 'native', 'tests', 'trend_store', 'golden', 'trend.json'), 'utf8'));

export const seededConfig = () => ({ ...golden().config, enabled: false }); // 見比べの間に、外へ巡回に出ない

export const open = (dataDir, options = {}) => new DatabaseSync(join(dataDir, 'tendentia.db'), options);

/** 表のそろった DB に、設定・取得・開いた記録を入れる。 */
export function seed(dataDir) {
  const { sitePrefs, snapshots, clicks, keys } = golden();
  const keyOf = new Map(keys);
  const db = open(dataDir);
  try {
    const setting = db.prepare('INSERT OR REPLACE INTO app_settings (key, value) VALUES (?, ?)');
    setting.run('trend_crawler.config', JSON.stringify(seededConfig()));
    setting.run('trend_crawler.interest', JSON.stringify(sitePrefs));
    const snapshot = db.prepare('INSERT INTO trend_snapshots (source_id, genre, fetched_at, ok, error) VALUES (?, ?, ?, ?, ?)');
    const item = db.prepare('INSERT INTO trend_items (snapshot_id, rank, title, subtitle, url, metric, item_key) VALUES (?, ?, ?, ?, ?, ?, ?)');
    for (const { sourceId, genre, fetchedAt, ok, error, items } of snapshots) {
      const { lastInsertRowid } = snapshot.run(sourceId, genre, fetchedAt, ok ? 1 : 0, error);
      for (const { rank, title, subtitle, url, metric } of items) item.run(lastInsertRowid, rank, title, subtitle, url, metric, keyOf.get(title) ?? title);
    }
    const click = db.prepare('INSERT INTO trend_clicks (item_key, genre, source_id, clicked_at) VALUES (?, ?, ?, ?)');
    for (const { user, key, genre, sourceId, at } of clicks) if (user === null) click.run(key, genre, sourceId, at);
  } finally { db.close(); }
}

/** 全部の表の行。書いた時刻だけは、2 つの版で違うので伏せる。 */
export function rowsOf(dataDir) {
  const db = open(dataDir, { readOnly: true });
  try {
    const tables = db.prepare("SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%' ORDER BY name").all();
    const started = new Date(Date.now() - 10 * 60_000).toISOString();
    const masked = (row) => Object.fromEntries(Object.entries(row).map(([name, value]) => [name, name.endsWith('_at') && value > started ? '(今)' : value]));
    return Object.fromEntries(tables.map(({ name }) => [name, db.prepare(`SELECT * FROM "${name}" ORDER BY rowid`).all().map(masked)]));
  } finally { db.close(); }
}

export function shapeOf(dataDir) {
  const db = open(dataDir, { readOnly: true });
  try {
    return db.prepare("SELECT type, name, tbl_name, sql FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%' ORDER BY rowid").all();
  } finally { db.close(); }
}
