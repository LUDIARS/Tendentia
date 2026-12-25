// 別の窓から届く符号のうち、決めた相手から来たものだけを受け取る
import assert from 'node:assert/strict';
import { afterEach, beforeEach, test } from 'node:test';
import { receiveCode } from '../../web/login.js';

const ORIGIN = 'https://cr.example.com';
const popup = {};
beforeEach(() => { globalThis.window = new EventTarget(); });
afterEach(() => { delete globalThis.window; });

const post = ({ origin = ORIGIN, source = popup, ...data }) =>
  window.dispatchEvent(Object.assign(new Event('message'), { origin, source, data: { type: 'cernere:auth', authCode: 'code', state: 'state', ...data } }));

test('違う相手、違う窓、違う state、形の違う符号は無視し、正しい 1 つを受け取る', async () => {
  const received = receiveCode(popup, ORIGIN, 'state', new AbortController().signal);
  post({ origin: 'https://evil.example', authCode: 'a' });
  post({ source: {}, authCode: 'b' });
  post({ state: 'wrong', authCode: 'c' });
  post({ type: 'other', authCode: 'd' });
  for (const authCode of ['', 3, 'x'.repeat(2049)]) post({ authCode });
  post({});
  post({ authCode: 'late' });
  assert.equal(await received, 'code');
});

test('中断されたら、待つのをやめて失敗にする', async () => {
  const controller = new AbortController();
  const received = receiveCode(popup, ORIGIN, 'state', controller.signal);
  controller.abort();
  await assert.rejects(received, /中断/);
  await assert.rejects(receiveCode(popup, ORIGIN, 'state', AbortSignal.abort()), /中断/);
});
