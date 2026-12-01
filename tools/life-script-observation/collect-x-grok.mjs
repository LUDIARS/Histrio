#!/usr/bin/env node
// X の投稿を Grok の x_search で集める (xAI Responses API)。
// 注意: x_search は検索結果をモデルが書き写して返すので、本文が原文どおりである保証は無い。
//       URL の無い行は捨て、verify-sample.mjs で抜き取りを人が原文と照らすこと (README)。
import { readFileSync } from 'node:fs';
import { appendJsonl, readJsonl, authorHasher, parseArgs, sleep } from './lib/io.mjs';
import { llmConfig, postJson, extractJson } from './lib/llm.mjs';

const args = parseArgs(process.argv.slice(2), { handles: '', from: '', to: '', 'window-days': 30, 'delay-ms': 1500, 'data-dir': 'data/observation' });
if (!args.handles || !args.from || !args.to) {
  console.error('使い方: node collect-x-grok.mjs --handles handles.csv --from 2025-01-01 --to 2026-12-01 [--window-days 30]\n  handles.csv: handle,group[,cohort] (1 行 1 アカウント、見出し行なし)');
  process.exit(2);
}
const cfg = llmConfig();
const out = `${args['data-dir']}/utterances.jsonl`;
const hash = authorHasher(args['data-dir']);
const seen = new Set(readJsonl(out).map((r) => r.id));
const accounts = readFileSync(args.handles, 'utf8').split('\n').map((l) => l.trim()).filter((l) => l && !l.startsWith('#')).map((l) => {
  const [handle, group, cohort] = l.split(',').map((s) => s.trim());
  if (!handle || !group) throw new Error(`handles の行が読めない: ${l}`);
  return { handle: handle.replace(/^@/, ''), group, cohort: cohort || null };
});

const day = 86400000, iso = (d) => new Date(d).toISOString().slice(0, 10);
const PROMPT = (handle, from, to) => `@${handle} が ${from} から ${to} の間に書いた投稿 (リポスト・引用元の本文・広告は除く) を x_search で探し、見つかった投稿だけを JSON 配列で返してください。
各要素は {"url": 投稿の URL, "posted_at": "YYYY-MM-DD", "text": 投稿の本文を一字一句そのまま}。
本文を要約・翻訳・補完しない。検索で見つからなかった投稿を書かない。見つからなければ [] を返す。JSON 以外を書かない。`;

function responseText(json) {
  if (typeof json.output_text === 'string') return json.output_text;
  const parts = [];
  for (const item of json.output ?? []) for (const c of item.content ?? []) if (typeof c.text === 'string') parts.push(c.text);
  if (!parts.length) throw new Error('応答に本文が無い');
  return parts.join('\n');
}

for (const acc of accounts) {
  let kept = 0;
  for (let start = Date.parse(args.from); start < Date.parse(args.to); start += args['window-days'] * day) {
    const from = iso(start), to = iso(Math.min(start + args['window-days'] * day, Date.parse(args.to)));
    const json = await postJson(`${cfg.baseUrl}/responses`, cfg.apiKey, {
      model: cfg.model, input: [{ role: 'user', content: PROMPT(acc.handle, from, to) }],
      tools: [{ type: 'x_search', allowed_x_handles: [acc.handle], from_date: from, to_date: to }],
    });
    let posts;
    try { posts = extractJson(responseText(json)); } catch (e) { console.warn(`@(${acc.group}) ${from}〜${to}: 応答を読めず飛ばした (${e.message})`); continue; }
    if (!Array.isArray(posts)) { console.warn(`${from}〜${to}: 配列でない応答を飛ばした`); continue; }
    const rows = [];
    for (const p of posts) {
      const m = /status\/(\d+)/.exec(p?.url ?? '');
      if (!m || typeof p.text !== 'string' || !p.text.trim()) continue; // URL の無い行は出所を確かめられないので捨てる
      const id = `x:${m[1]}`;
      if (seen.has(id)) continue;
      seen.add(id);
      const t = Date.parse(p.posted_at);
      rows.push({ source: 'x', id, author: hash(`x:${acc.handle.toLowerCase()}`), group: acc.group, cohort: acc.cohort, t: Number.isFinite(t) ? Math.floor(t / 1000) : null, polarity: null, text: p.text, url: p.url, verbatim: 'unverified' });
    }
    appendJsonl(out, rows); kept += rows.length;
    await sleep(args['delay-ms']);
  }
  console.log(`${acc.group}: 1 アカウント ${kept} 件`);
}
