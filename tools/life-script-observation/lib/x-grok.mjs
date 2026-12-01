import { extractJson } from './llm.mjs';

const DAY = 86_400_000;
const isoDay = (value) => new Date(value).toISOString().slice(0, 10);

export function grokRequest(model, handle, start, end) {
  const from = isoDay(start), to = isoDay(end - DAY);
  return {
    model, store: false, include: ['no_inline_citations'],
    input: [{ role: 'user', content: `@${handle} が ${from} から ${to} まで (両端の日を含む) に書いた投稿を x_search で探してください。リポスト・引用元の本文・広告を除き、見つかった投稿の URL と UTC 日付 (YYYY-MM-DD)、原文を posts に返してください。要約・翻訳・補完をせず、見つからなければ空の配列を返してください。` }],
    tools: [{ type: 'x_search', allowed_x_handles: [handle], from_date: from, to_date: to }],
    text: { format: {
      type: 'json_schema', name: 'x_posts', strict: true,
      schema: {
        type: 'object', additionalProperties: false, required: ['posts'],
        properties: { posts: { type: 'array', items: {
          type: 'object', additionalProperties: false, required: ['url', 'posted_at', 'text'],
          properties: { url: { type: 'string' }, posted_at: { type: 'string' }, text: { type: 'string' } },
        } } },
      },
    } },
  };
}

function statusUrl(value) {
  if (typeof value !== 'string') return null;
  const url = URL.parse(value);
  if (!url || url.protocol !== 'https:' || !['x.com', 'www.x.com', 'twitter.com', 'www.twitter.com'].includes(url.hostname)) return null;
  return /^\/(?:i\/(?:web\/)?|([a-z0-9_]+)\/)status\/(\d+)\/?$/i.exec(url.pathname);
}

export function grokPosts(json, account, { start, end, period = start }) {
  const parts = (json.output ?? []).flatMap((item) => item.content ?? []).filter((part) => typeof part.text === 'string');
  const sources = [...(json.citations ?? []), ...parts.flatMap((part) => part.annotations ?? [])];
  const cited = new Set(sources.map((source) => statusUrl(typeof source === 'string' ? source : source?.url)?.[2]).filter(Boolean));
  const parsed = extractJson(json.output_text ?? parts.map((part) => part.text).join('\n'));
  const posts = Array.isArray(parsed) ? parsed : parsed?.posts;
  if (!Array.isArray(posts)) throw new Error('Grok 応答に posts 配列がありません');
  const result = [];
  for (const post of posts) {
    const match = statusUrl(post?.url);
    const date = post?.posted_at;
    if (!match || !cited.has(match[2]) || (match[1] && match[1].toLowerCase() !== account.handle)
      || !/^\d{4}-\d{2}-\d{2}$/.test(date ?? '') || typeof post.text !== 'string' || !post.text.trim()) continue;
    const timestamp = Date.parse(date);
    if (!Number.isFinite(timestamp) || isoDay(timestamp) !== date || timestamp < start || timestamp >= end) continue;
    result.push({
      source: 'x', externalId: match[2], author: account.handle, group: account.group, cohort: account.cohort,
      t: timestamp / 1000, polarity: null, text: post.text, verbatim: 'unverified', period: period / 1000,
      url: 'https://x.com/i/status/' + match[2],
    });
  }
  return result;
}
