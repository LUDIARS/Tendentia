// 入っている Chrome を画面なしで動かし、DevTools の口で 1 枚のページを操作する。npm の部品は使わない
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { setTimeout as sleep } from 'node:timers/promises';

async function debuggerUrl(child) {
  let output = '';
  child.stderr.setEncoding('utf8');
  for await (const chunk of child.stderr) {
    output += chunk;
    const found = output.match(/DevTools listening on (ws:\S+)/);
    if (found) return found[1];
  }
  throw new Error(`Chrome が起動しない:\n${output}`);
}

/** 1 つの接続で、命令の答えと、出来事を受け取る。 */
async function connect(url) {
  const socket = new WebSocket(url);
  await once(socket, 'open');
  const waiting = new Map();
  const listeners = [];
  let last = 0;
  socket.addEventListener('message', ({ data }) => {
    const { id, result, error, method, params } = JSON.parse(data);
    if (!id) { for (const listen of listeners) listen(method, params); return; }
    const { resolve, reject } = waiting.get(id);
    waiting.delete(id);
    if (error) reject(new Error(error.message)); else resolve(result);
  });
  return {
    listen: (listener) => listeners.push(listener),
    send(method, params = {}, sessionId = undefined) {
      const { promise, resolve, reject } = Promise.withResolvers();
      waiting.set(last += 1, { resolve, reject });
      socket.send(JSON.stringify({ id: last, method, params, sessionId }));
      return promise;
    },
    close: () => socket.close(),
  };
}

export async function openPage(executable, url, { width, height }) {
  const profile = mkdtempSync(join(tmpdir(), 'tendentia-chrome-'));
  const child = spawn(executable, ['--headless=new', '--no-first-run', '--no-default-browser-check', '--remote-debugging-port=0', `--user-data-dir=${profile}`, 'about:blank'], { stdio: ['ignore', 'ignore', 'pipe'] });
  const devtools = await connect(await debuggerUrl(child));
  child.stderr.resume();
  const { targetId } = await devtools.send('Target.createTarget', { url: 'about:blank' });
  const { sessionId } = await devtools.send('Target.attachToTarget', { targetId, flatten: true });
  const send = (method, params) => devtools.send(method, params, sessionId);
  const problems = []; // 画面の中で起きた、受け止められていない失敗
  devtools.listen((method, params) => {
    if (method === 'Runtime.exceptionThrown') problems.push(params.exceptionDetails.exception?.description ?? params.exceptionDetails.text);
  });
  await send('Runtime.enable');
  await send('Page.enable');
  const page = {
    problems,
    resize: (next) => send('Emulation.setDeviceMetricsOverride', { width: next.width, height: next.height, deviceScaleFactor: 1, mobile: false }),
    goto: (address) => send('Page.navigate', { url: address }),
    async run(action, ...args) {
      const expression = `(${action})(...${JSON.stringify(args)})`;
      const { result, exceptionDetails } = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true, userGesture: true });
      if (exceptionDetails) throw new Error(exceptionDetails.exception?.description ?? exceptionDetails.text);
      return result.value;
    },
    async press(key) {
      const code = { Enter: 13, Escape: 27 }[key];
      for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key, code: key, windowsVirtualKeyCode: code });
    },
    async close() {
      const ended = once(child, 'exit');
      await devtools.send('Browser.close').catch(() => child.kill()); // 閉じる途中で切れても、終わりは下で待つ
      await ended;
      rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
    },
  };
  await page.resize({ width, height });
  await page.goto(url);
  return page;
}

/** 画面が条件を満たすまで待つ。満たさなければ、何を待っていたかを添えて失敗にする。 */
export async function until(page, what, condition, ...args) {
  for (let attempt = 0; attempt < 100; attempt += 1) {
    const isMet = await page.run(condition, ...args).catch(() => false); // 読み込みの途中は、まだ部品が無い
    if (isMet) return;
    await sleep(100);
  }
  assert.fail(`${what}を待ったが、そうならない。画面の失敗: ${page.problems.join(' / ') || 'なし'}`);
}
