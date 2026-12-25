// 本物の Chrome で、C++ 版の画面をひととおり操作する。失敗すれば 1 で終わる。npm の部品は要らない。
//   node native/browser/run.mjs --native <tendentia-server> --chrome <Chrome>      (Node 24 以上)
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { startNative } from '../parity/lib/editions.mjs';
import { open, seed } from '../parity/lib/seed.mjs';
import { openPage } from './chrome.mjs';
import { runScenario } from './scenario.mjs';

const { values: args } = parseArgs({ options: { native: { type: 'string' }, chrome: { type: 'string' } } });
assert(args.native && args.chrome, '--native <tendentia-server> と --chrome <Chrome> が要ります');

const dataDir = mkdtempSync(join(tmpdir(), 'tendentia-browser-'));
execFileSync(resolve(args.native), ['migrate', '--data', dataDir]);
seed(dataDir);
const db = open(dataDir, { readOnly: true });
const edition = await startNative(resolve(args.native), dataDir);
let page;
try {
  page = await openPage(args.chrome, edition.base, { width: 1280, height: 900 });
  await runScenario(page, {
    url: edition.base,
    api: async (name) => (await fetch(`${edition.base}/api/trend-crawler/${name}`)).json(),
    clicks: () => db.prepare('SELECT COUNT(*) AS n FROM trend_clicks').get().n,
  });
  console.log('画面の操作は、ひととおり通った');
} finally {
  await page?.close();
  await edition.stop();
  db.close();
  rmSync(dataDir, { recursive: true, force: true });
}
