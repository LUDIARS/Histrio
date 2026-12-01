import { getJson } from './retry.mjs';
import { contract } from '../contract-runtime.mjs'; /* augur-inject:import:6f96366a */
import augurContract_c80974ff from '../contracts/steam.mjs'; /* augur-inject:contract-predicate:f8ad0c52 */

export function steamRequest(app, languages, { cursor = '*', polarity = 'all', size = 100, key } = {}) {
  const url = new URL('https://api.steampowered.com/IUserReviewsService/GetAppReviews/v1/');
  url.searchParams.set('input_json', JSON.stringify({
    appid: app, filter: 1, languages, cursor, review_type: { all: 0, pos: 1, neg: 2 }[polarity],
    purchase_type: 1, num_per_page: size,
  }));
  if (key) url.searchParams.set('key', key);
  return url;
}
// @ts-expect-error augur-inject
steamRequest = contract(steamRequest, { ...augurContract_c80974ff, contractId: 'C-18', mode: 'observe', sample: 1, where: 'lib/steam-api.mjs:3', rule: 'contract-wrap', id: 'c80974ff' }); /* augur-inject:contract-wrap:c80974ff */

async function steamJson(response) {
  // uint64 が JSON 数値で来ても、丸める前の桁で投稿者と投稿を区別する。
  return JSON.parse(await response.text(), (key, value, context) => {
    if ((key === 'steamid' || key === 'recommendationid') && typeof value === 'number') return context.source;
    return value;
  });
}

export function steamPage(json, app) {
  const payload = json.response ?? json;
  const { reviews, cursor, query_summary: summary } = payload;
  if (reviews === undefined && (summary?.num_reviews === 0 || payload.total_matching === 0)) {
    return { posts: [], cursor: null };
  }
  if (!Array.isArray(reviews)) throw new Error('Steam 応答に reviews 配列がありません');
  const posts = [];
  for (const review of reviews) {
    if (!review.recommendationid || !review.author?.steamid || typeof review.voted_up !== 'boolean'
      || typeof review.review !== 'string' || !review.review.trim()) continue;
    posts.push({
      source: 'steam', externalId: review.recommendationid, author: review.author.steamid,
      group: 'steam-app-' + app, t: review.timestamp_created ?? null,
      polarity: review.voted_up ? 'pos' : 'neg', text: review.review,
    });
  }
  return { posts, cursor: reviews.length ? cursor : null };
}

export async function fetchSteamReviews(app, languages, {
  limit, balance, key, delay, wait, fetchImpl,
}) {
  const collect = async (polarity, quota) => {
    const posts = new Map();
    const visited = new Set();
    let cursor = '*';
    while (posts.size < quota && cursor && !visited.has(cursor)) {
      visited.add(cursor);
      const url = steamRequest(app, languages, { cursor, polarity, size: Math.min(100, quota - posts.size), key });
      const json = await getJson(url, { fetchImpl, wait, decode: steamJson });
      const page = steamPage(json, app);
      for (const post of page.posts) {
        if (posts.size === quota) break;
        if (polarity === 'all' || post.polarity === polarity) posts.set(post.externalId, post);
      }
      cursor = page.cursor;
      if (posts.size < quota && cursor && !visited.has(cursor)) await wait(delay);
    }
    return [...posts.values()];
  };
  if (!balance) return collect('all', limit);
  const pos = await collect('pos', Math.floor(limit / 2));
  if (pos.length) await wait(delay);
  const neg = await collect('neg', pos.length);
  return [...pos.slice(0, neg.length), ...neg];
}
