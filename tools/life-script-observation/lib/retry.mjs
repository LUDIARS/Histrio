import { sleep } from './io.mjs';

export async function getJson(url, {
  headers, fetchImpl = fetch, wait = sleep, now = Date.now, retries = 3, decode = (response) => response.json(),
} = {}) {
  for (let attempt = 0; ; attempt++) {
    const response = await fetchImpl(url, { headers, redirect: 'error', signal: AbortSignal.timeout(60_000) });
    if (response.ok) return decode(response);
    if (response.status !== 429 || attempt === retries) {
      await response.body?.cancel();
      throw new Error(`${url.hostname}${url.pathname}: HTTP ${response.status}`);
    }
    const value = response.headers.get('retry-after');
    const reset = Number(response.headers.get('x-rate-limit-reset'));
    const ms = value && /^\d+$/.test(value) ? Number(value) * 1000
      : value ? Date.parse(value) - now() : reset ? reset * 1000 - now() : NaN;
    await response.body?.cancel();
    await wait(Number.isFinite(ms) ? Math.max(0, ms) : 1000 * 2 ** attempt);
  }
}
