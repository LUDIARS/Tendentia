// Cernere のログイン。別の窓で本人を確かめ、受け取った符号をサーバに渡す (PKCE)
const TIMEOUT_MS = 5 * 60_000;
const JSON_TYPE = { 'Content-Type': 'application/json' };

/** 失敗なら、サーバが返した理由を投げる。 */
export async function send(method, path, body, options = {}) {
  const response = await fetch(path, { method, headers: JSON_TYPE, body: JSON.stringify(body), ...options });
  const text = await response.text();
  if (response.ok) return text;
  throw new Error(reasonOf(text) || `HTTP ${response.status}`);
}

export function reasonOf(text) {
  try { return JSON.parse(text).error ?? ''; } catch { return ''; } // JSON でない応答は、番号だけを見せる
}

const base64url = (bytes) => btoa(String.fromCharCode(...bytes)).replaceAll('+', '-').replaceAll('/', '_').replaceAll('=', '');
const randomToken = () => base64url(crypto.getRandomValues(new Uint8Array(32)));

/** popup が origin から state 付きで返す符号を待つ。signal が止まれば、聞くのをやめて失敗にする。 */
export function receiveCode(popup, origin, state, signal) {
  return new Promise((resolve, reject) => {
    const stop = () => {
      window.removeEventListener('message', listen);
      signal.removeEventListener('abort', refuse);
    };
    const refuse = () => { stop(); reject(new Error('ログインが中断されました')); };
    const listen = ({ data, origin: from, source }) => {
      if (from !== origin || source !== popup || data?.type !== 'cernere:auth' || data.state !== state) return;
      if (typeof data.authCode !== 'string' || !data.authCode || data.authCode.length > 2048) return;
      stop();
      resolve(data.authCode);
    };
    window.addEventListener('message', listen);
    signal.addEventListener('abort', refuse, { once: true });
    if (signal.aborted) refuse();
  });
}

/** 終わったら成功。窓が閉じられた、時間が切れた、signal が止まったときは失敗。 */
export async function logIn(cernereUrl, signal) {
  const popup = window.open('about:blank', `tendentia-login-${randomToken()}`, 'width=540,height=740');
  if (!popup) throw new Error('ログイン用のポップアップを許可してください');
  const closed = new AbortController();
  const watch = setInterval(() => { if (popup.closed) closed.abort(); }, 500);
  const owned = AbortSignal.any([signal, closed.signal, AbortSignal.timeout(TIMEOUT_MS)]);
  let nonce;
  try {
    const verifier = randomToken();
    const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(verifier));
    const challenge = base64url(new Uint8Array(digest));
    const state = randomToken();
    const started = JSON.parse(await send('POST', '/api/session/login/start', { challenge, state }, { signal: owned }));
    nonce = started.nonce;
    const url = new URL('/composite/login', cernereUrl);
    url.search = new URLSearchParams({ origin: location.origin, client_id: started.clientId, code_challenge: challenge, state });
    const received = receiveCode(popup, url.origin, state, owned);
    popup.location.href = url.href;
    const code = await received;
    clearInterval(watch); // Cernere は渡し終えると窓を閉じる。そこからは中断とみなさない
    await send('POST', '/api/session/login/complete', { code, nonce, state, verifier }, { signal: owned });
    nonce = undefined;
  } finally {
    clearInterval(watch);
    popup.close();
    // 応答を受け取れなかったときも、出来上がったかもしれないログインを残さない。届かなければ期限で切れる
    if (nonce) send('POST', '/api/session/login/cancel', { nonce }, { keepalive: true, signal: AbortSignal.timeout(10_000) }).catch(() => {});
  }
}
