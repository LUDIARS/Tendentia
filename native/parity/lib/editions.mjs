// 見比べのために、Node 版と C++ 版を、それぞれ空いているポートと別のデータの置き場所で動かす。
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { createServer } from 'node:net';
import { dirname, join } from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';

export const repoDir = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

async function freePort() {
  const server = createServer().listen(0, '127.0.0.1');
  await once(server, 'listening');
  const { port } = server.address();
  server.close();
  await once(server, 'close');
  return port;
}

/** 環境は要るものだけを渡す (手元の設定が結果に混ざらないように)。 */
function environment(port, dataDir, extra) {
  const kept = ['PATH', 'SystemRoot', 'TEMP', 'TMP', 'TMPDIR', 'LANG', 'LC_ALL'];
  return {
    ...Object.fromEntries(kept.filter((name) => process.env[name]).map((name) => [name, process.env[name]])),
    TENDENTIA_PORT: String(port), TENDENTIA_DATA_DIR: dataDir, ...extra,
  };
}

async function start(name, command, args, dataDir, extra) {
  const port = await freePort();
  const child = spawn(command, args, { cwd: repoDir, env: environment(port, dataDir, extra), stdio: ['ignore', 'pipe', 'pipe'] });
  let output = '';
  for (const stream of [child.stdout, child.stderr]) stream.on('data', (chunk) => { output += chunk; });
  const base = `http://127.0.0.1:${port}`;
  for (let attempt = 0; ; attempt += 1) {
    if (await fetch(`${base}/health`).then((response) => response.ok, () => false)) break;
    assert(attempt < 100 && child.exitCode === null, `${name} が起動しない:\n${output}`);
    await sleep(100);
  }
  return {
    name, base,
    async stop() {
      if (child.exitCode !== null) return;
      const ended = once(child, 'exit');
      child.kill('SIGTERM');
      await ended;
    },
  };
}

export const startNode = (dataDir, extra = {}) =>
  start('Node 版', process.execPath, [join(repoDir, 'src', 'main.ts')], dataDir, extra);
export const startNative = (executable, dataDir, extra = {}) => start('C++ 版', executable, [], dataDir, extra);
