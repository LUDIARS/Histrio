#!/usr/bin/env node
// 抜き取り。--purpose label: 人が判定する用 (本文だけ、順番は入れ替え済み)。
//           --purpose verify: X の本文が原文どおりかを人が URL と照らす用。
import { readJsonl, parseArgs, writeText } from './lib/io.mjs';
import { rng, shuffled } from './lib/stats.mjs';

const args = parseArgs(process.argv.slice(2), { purpose: 'label', n: 200, seed: 1, source: '', 'data-dir': 'data/observation' });
let rows = readJsonl(`${args['data-dir']}/utterances.jsonl`);
if (args.source) rows = rows.filter((r) => r.source === args.source);
if (args.purpose === 'verify') rows = rows.filter((r) => r.source === 'x' && r.url);
const picked = shuffled(rows, rng(args.seed)).slice(0, args.n);
const out = `${args['data-dir']}/sample.${args.purpose}.jsonl`;
writeText(out, picked.map((r) => JSON.stringify(args.purpose === 'verify'
  ? { id: r.id, url: r.url, text: r.text, same_as_original: null }
  : { id: r.id, text: r.text, outcome: null, pattern: null, target: null })).join('\n') + '\n');
console.log(`${picked.length} 件を ${out} に書いた`);
