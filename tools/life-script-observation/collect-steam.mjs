#!/usr/bin/env node
// Steam のアプリ別レビュー (appreviews) を集める。API キー不要。本文と ID は git 管理外のデータ置き場にだけ書く。
import { appendJsonl, readJsonl, authorHasher, parseArgs, sleep } from './lib/io.mjs';

const args = parseArgs(process.argv.slice(2), { apps: '', language: 'japanese', 'max-per-app': 1000, 'delay-ms': 1200, 'data-dir': 'data/observation' });
const apps = args.apps.split(',').map((s) => s.trim()).filter(Boolean);
if (!apps.length) { console.error('使い方: node collect-steam.mjs --apps 123,456 [--language japanese] [--max-per-app 1000]'); process.exit(2); }

const out = `${args['data-dir']}/utterances.jsonl`;
const hash = authorHasher(args['data-dir']);
const seen = new Set(readJsonl(out).map((r) => r.id));

for (const app of apps) {
  let cursor = '*', got = 0;
  while (got < args['max-per-app']) {
    const url = `https://store.steampowered.com/appreviews/${encodeURIComponent(app)}?json=1&filter=recent&language=${encodeURIComponent(args.language)}&purchase_type=all&num_per_page=100&cursor=${encodeURIComponent(cursor)}`;
    const res = await fetch(url, { signal: AbortSignal.timeout(60000) });
    if (!res.ok) throw new Error(`app ${app}: appreviews が ${res.status} を返した`);
    const json = await res.json();
    if (json.success !== 1) throw new Error(`app ${app}: success=${json.success}`);
    const reviews = json.reviews ?? [];
    if (!reviews.length) break;
    const rows = [];
    for (const r of reviews) {
      const id = `steam:${r.recommendationid}`;
      if (seen.has(id) || !r.author?.steamid || !r.review?.trim()) continue;
      seen.add(id);
      rows.push({ source: 'steam', id, author: hash(`steam:${r.author.steamid}`), group: `steam-app-${app}`, t: r.timestamp_created, polarity: r.voted_up ? 'pos' : 'neg', text: r.review });
    }
    appendJsonl(out, rows);
    got += reviews.length;
    if (!json.cursor || json.cursor === cursor) break;
    cursor = json.cursor;
    await sleep(args['delay-ms']);
  }
  console.log(`app ${app}: ${got} 件を読んだ`);
}
