// Node 版と C++ 版を並べて動かし、HTTP の応答と、終わったときの DB を比べる。違いがあれば 1 で終わる。
//   node native/parity/run.mjs --native <tendentia-server>      (Node 24 以上。先に npm ci)
import assert from 'node:assert/strict';
import { once } from 'node:events';
import { mkdtempSync, rmSync } from 'node:fs';
import { request as httpRequest } from 'node:http';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { text } from 'node:stream/consumers';
import { parseArgs } from 'node:util';
import { startNative, startNode } from './lib/editions.mjs';
import { LOCAL, PUBLIC, PUBLIC_ORIGIN, UNKNOWN_HOST } from './lib/requests.mjs';
import { rowsOf, seed, shapeOf } from './lib/seed.mjs';

const { values: args } = parseArgs({ options: { native: { type: 'string' } } });
assert(args.native, '--native <tendentia-server> が要ります');

const COMPARED_HEADERS = ['content-type', 'cache-control', 'set-cookie'];

// fetch は Host を選べないので、node:http で送る
async function answer(edition, { method, path, headers, body }) {
  const length = body === undefined ? {} : { 'content-length': Buffer.byteLength(body) }; // DELETE には node:http が付けない
  const request = httpRequest(edition.base + path, { method, headers: { ...headers, ...length } });
  request.end(body);
  const [response] = await once(request, 'response');
  return {
    status: response.statusCode,
    headers: Object.fromEntries(COMPARED_HEADERS.map((name) => [name, response.headers[name]])),
    body: rounded(await text(response)),
  };
}

// 興味の度合いは対数から出すので、最後の桁だけは違ってよい (spec/plan/cpp-port.md)
const rounded = (body) => body.replace(/-?\d+\.\d{10,}(?:e-?\d+)?/g, (number) => Number(number).toFixed(12));

let failures = 0;
let compared = 0;
function compare(title, native, node) {
  compared += 1;
  try {
    assert.deepEqual(native, node);
  } catch (error) {
    failures += 1;
    console.log(`FAIL ${title}\n${error.message}`);
  }
}

const work = mkdtempSync(join(tmpdir(), 'tendentia-parity-'));

/** 1 つの役割で 2 つの版を起こし、同じ DB から始めて、同じ要求を同じ順に流す。 */
async function compareRole(role, environment, requests) {
  const editions = [];
  try {
    const folders = { node: join(work, role, 'node'), native: join(work, role, 'native') };
    const shared = { TENDENTIA_ROLE: role, TENDENTIA_SELF_URL: PUBLIC_ORIGIN, ...environment };
    editions.push(await startNode(folders.node, shared));
    editions.push(await startNative(resolve(args.native), folders.native, shared));
    const [node, native] = editions;
    compare(`${role}: 作ったばかりの DB の表と索引`, shapeOf(folders.native), shapeOf(folders.node));
    seed(folders.node);
    seed(folders.native);
    for (const [index, request] of requests.entries()) {
      const title = `${role} ${index}: ${request.method} ${request.path} (${request.headers.host ?? 'この端末'})`;
      compare(title, await answer(native, request), await answer(node, request));
    }
    compare(`${role}: 終わりの全部の行`, rowsOf(folders.native), rowsOf(folders.node));
  } finally {
    for (const edition of editions) await edition.stop();
  }
}

try {
  const requests = [...LOCAL, ...PUBLIC, ...UNKNOWN_HOST];
  await compareRole('collector', {}, requests);
  // 写しの元は、つながらない宛先にする
  await compareRole('viewer', { TENDENTIA_UPSTREAM_URL: 'https://127.0.0.1:1' }, requests);
} finally {
  rmSync(work, { recursive: true, force: true });
}
console.log(`${compared} 件を比べて、違いは ${failures} 件`);
process.exitCode = failures === 0 ? 0 : 1;
