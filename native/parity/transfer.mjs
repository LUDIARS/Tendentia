// Node 版と C++ 版で、データの書き出しと取り込みを比べる。互いのファイルを読めることも確かめる。違いがあれば 1 で終わる。
//   node native/parity/transfer.mjs --native <tendentia-server>      (Node 24 以上。先に npm ci)
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import Database from 'better-sqlite3';
import { repoDir } from './lib/editions.mjs';
import { rowsOf, seed } from './lib/seed.mjs';

const { values: args } = parseArgs({ options: { native: { type: 'string' } } });
assert(args.native, '--native <tendentia-server> が要ります');
const native = resolve(args.native);

const script = (name) => [process.execPath, join(repoDir, 'scripts', name)];
const editions = {
  node: { export: script('site/export-data.mjs'), import: script('site/import-data.mjs'), memoria: script('migrate-from-memoria.mjs') },
  native: { export: [native, 'data-export'], import: [native, 'data-import'], memoria: [native, 'memoria-export'] },
};

function run([command, ...leading], options, dataDir) {
  const done = spawnSync(command, [...leading, ...options], { cwd: repoDir, encoding: 'utf8', env: { ...process.env, TENDENTIA_DATA_DIR: dataDir } });
  assert.equal(done.error, undefined);
  return done;
}
const sha256 = (path) => createHash('sha256').update(readFileSync(path)).digest('hex');
/** 書き出した時刻だけは違うので伏せる。 */
const contentOf = (path) => readFileSync(path, 'utf8').replace(/"exportedAt":"[^"]+"/, '"exportedAt":"(今)"');
const withoutHash = (text) => text.replace(/[0-9a-f]{64}/, '(sha256)');

const work = mkdtempSync(join(tmpdir(), 'tendentia-transfer-'));
try {
  const source = join(work, 'source');
  assert.equal(run([native, 'migrate'], ['--data', source], source).status, 0);
  seed(source);
  const db = new Database(join(source, 'tendentia.db'));
  db.prepare('INSERT INTO app_settings (key, value) VALUES (?, ?)').run('other.setting', '運ばない');
  db.prepare('INSERT INTO user_interest (user_id, value, updated_at) VALUES (?, ?, ?)').run('u1', '{"keywords":["猫"]}', '2026-10-14T02:00:00.000Z');
  db.prepare('INSERT INTO user_clicks (user_id, item_key, title, genre, source_id, clicked_at) VALUES (?, ?, ?, ?, ?, ?)')
    .run('u1', 'k', '制御文字 \u0001 と "引用" と \\ と \u2028 と 🐈', 'tech', 'hn', '2026-10-14T03:00:00.000Z');
  db.close();

  const bundles = {};
  const exported = {};
  for (const [name, commands] of Object.entries(editions)) {
    bundles[name] = join(work, `${name}.bundle`);
    exported[name] = run(commands.export, ['--output', bundles[name]], source);
    assert.equal(exported[name].status, 0, exported[name].stderr);
    assert.equal(run(commands.export, ['--output', bundles[name]], source).status, 1, `${name}: 上書きした`);
    const migrated = join(work, `${name}-memoria.bundle`);
    const moved = run(commands.memoria, ['--memoria-db', join(source, 'tendentia.db'), '--output', migrated], source);
    assert.equal(moved.status, 0, moved.stderr);
    assert(moved.stdout.includes(sha256(migrated)));
    assert.equal(contentOf(migrated), contentOf(bundles[name]));
    const empty = join(work, `${name}-empty.bundle`);
    assert.equal(run(commands.export, ['--output', empty], join(work, 'none')).status, 0);
    bundles[`${name}Empty`] = empty;
  }
  assert.equal(contentOf(bundles.native), contentOf(bundles.node));
  assert.equal(contentOf(bundles.nativeEmpty), contentOf(bundles.nodeEmpty));
  assert.equal(withoutHash(exported.native.stdout), withoutHash(exported.node.stdout));

  // それぞれのファイルを、もう片方の版でも取り込む
  const expected = rowsOf(source);
  expected.app_settings = expected.app_settings.filter(({ key }) => key !== 'other.setting');
  const byKey = (rows) => ({ ...rows, app_settings: rows.app_settings.toSorted((a, b) => (a.key < b.key ? -1 : 1)) });
  for (const [reader, commands] of Object.entries(editions)) {
    for (const writer of Object.keys(editions)) {
      const target = join(work, `${reader}-from-${writer}`);
      const options = ['--input', bundles[writer], '--sha256', sha256(bundles[writer])];
      const imported = run(commands.import, options, target);
      assert.equal(imported.status, 0, imported.stderr);
      assert.deepEqual(byKey(rowsOf(target)), byKey(expected), `${writer} の書き出しを ${reader} が取り込んだ結果`);
      assert.equal(run(commands.import, options, target).status, 1, `${reader}: データがあるのに取り込んだ`);
    }
    const broken = join(work, 'broken.bundle');
    writeFileSync(broken, '{"service":"memoria"}');
    const untouched = join(work, `${reader}-untouched`);
    assert.equal(run(commands.import, ['--input', broken, '--sha256', sha256(broken)], untouched).status, 1);
    assert.equal(existsSync(join(untouched, 'tendentia.db')), false);
  }
  console.log('データの書き出しと取り込みは、2 つの版で同じ');
} finally {
  rmSync(work, { recursive: true, force: true });
}
