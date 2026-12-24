// Node 版と C++ 版を並べて動かし、DB の形と HTTP の応答を比べる。違いがあれば 1 で終わる。
//   node native/parity/run.mjs --native <tendentia-server>      (Node 24 以上。先に npm ci)
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import Database from 'better-sqlite3';
import { startNative, startNode } from './lib/editions.mjs';

const { values: args } = parseArgs({ options: { native: { type: 'string' } } });
assert(args.native, '--native <tendentia-server> が要ります');

/** 外へ取りに行かない要求だけを並べる。 */
const REQUESTS = [
  { path: '/health' },
  { method: 'HEAD', path: '/health' },
];

const COMPARED_HEADERS = ['content-type', 'cache-control'];

async function answer(edition, { method = 'GET', path, headers, body }) {
  const response = await fetch(edition.base + path, { method, headers, body });
  return {
    status: response.status,
    headers: Object.fromEntries(COMPARED_HEADERS.map((name) => [name, response.headers.get(name)])),
    body: await response.text(),
  };
}

function shapeOf(dataDir) {
  const db = new Database(join(dataDir, 'tendentia.db'), { readonly: true });
  try {
    return db.prepare("SELECT type, name, tbl_name, sql FROM sqlite_schema WHERE name NOT LIKE 'sqlite_%' ORDER BY rowid").all();
  } finally { db.close(); }
}

let failures = 0;
function compare(title, native, node) {
  try {
    assert.deepEqual(native, node);
    console.log(`ok   ${title}`);
  } catch (error) {
    failures += 1;
    console.log(`FAIL ${title}\n${error.message}`);
  }
}

const work = mkdtempSync(join(tmpdir(), 'tendentia-parity-'));
const editions = [];
try {
  const nodeData = join(work, 'node');
  const nativeData = join(work, 'native');
  // viewer は巡回をしない。写しの元は、つながらない宛先にする
  const viewer = { TENDENTIA_ROLE: 'viewer', TENDENTIA_UPSTREAM_URL: 'https://127.0.0.1:1' };
  editions.push(await startNode(nodeData, viewer));
  editions.push(await startNative(resolve(args.native), nativeData, viewer));
  const [node, native] = editions;
  for (const request of REQUESTS) {
    compare(`${request.method ?? 'GET'} ${request.path}`, await answer(native, request), await answer(node, request));
  }
  compare('DB の表と索引', shapeOf(nativeData), shapeOf(nodeData));
} finally {
  for (const edition of editions) await edition.stop();
  rmSync(work, { recursive: true, force: true });
}
process.exitCode = failures === 0 ? 0 : 1;
