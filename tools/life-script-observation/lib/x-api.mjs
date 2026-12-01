import { getJson } from './retry.mjs';
import { contract } from '../contract-runtime.mjs'; /* augur-inject:import:eeabebec */
import augurContract_7bfb9c40 from '../contracts/x.mjs'; /* augur-inject:contract-predicate:57374081 */

export function xRequest(handle, start, end, { maxResults, token } = {}) {
  const url = new URL('https://api.x.com/2/tweets/search/all');
  url.search = new URLSearchParams({
    query: `from:${handle} -is:retweet`,
    start_time: new Date(start).toISOString(), end_time: new Date(end).toISOString(),
    max_results: String(maxResults ?? 100), 'post.fields': 'created_at,note_post',
  });
  if (token) url.searchParams.set('next_token', token);
  return url;
}
// @ts-expect-error augur-inject
xRequest = contract(xRequest, { ...augurContract_7bfb9c40, contractId: 'C-19', mode: 'observe', sample: 1, where: 'lib/x-api.mjs:3', rule: 'contract-wrap', id: '7bfb9c40' }); /* augur-inject:contract-wrap:7bfb9c40 */

export function xPage(json, account, { start, end }) {
  if (!Array.isArray(json.data) && json.meta?.result_count !== 0) {
    throw new Error('X 応答に data 配列または空結果の meta がありません');
  }
  const posts = [];
  for (const post of json.data ?? []) {
    const published = Date.parse(post.created_at);
    const text = post.note_post?.text ?? post.note_tweet?.text ?? post.text;
    if (!/^\d+$/.test(post.id ?? '') || typeof text !== 'string' || !text.trim()
      || !Number.isFinite(published) || published < start || published >= end) continue;
    posts.push({
      source: 'x', externalId: post.id, author: account.handle, group: account.group, cohort: account.cohort,
      t: Math.floor(published / 1000), polarity: null, text, period: start / 1000, verbatim: 'api',
      url: 'https://x.com/i/status/' + post.id,
    });
  }
  return { posts, token: json.meta?.next_token };
}

export async function fetchXPosts(account, range, { bearer, limit, maxResults, wait, fetchImpl }) {
  const headers = { authorization: `Bearer ${bearer}` };
  const visited = new Set(), posts = new Map();
  let token;
  do {
    visited.add(token);
    const size = Math.max(10, Math.min(maxResults, limit - posts.size));
    const url = xRequest(account.handle, range.start, range.end, { maxResults: size, token });
    const page = xPage(await getJson(url, { headers, wait, fetchImpl }), account, range);
    for (const post of page.posts) {
      if (posts.size === limit) break;
      posts.set(post.externalId, post);
    }
    token = page.token;
  } while (posts.size < limit && token && !visited.has(token));
  return [...posts.values()];
}
