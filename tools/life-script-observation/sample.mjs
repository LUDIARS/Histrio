#!/usr/bin/env node
// 抜き取り。--purpose label: 人が判定する用 (本文だけ、順番は入れ替え済み)。
//           --purpose verify: X の本文が原文どおりかを人が URL と照らす用。
import { fileURLToPath } from 'node:url';
import { readJsonl, parseArgs, writeText } from './lib/io.mjs';
import { rng, shuffled } from './lib/stats.mjs';
import { observationPartition } from './lib/partition.mjs';

export function sampleRows(rows, links, { purpose, n, seed }) {
  if (purpose !== 'label' && purpose !== 'verify') throw new Error('--purpose は label か verify です');
  if (!Number.isSafeInteger(n) || n < 0) throw new Error('--n は非負の整数です');
  const urls = new Map(links.map(({ id, url }) => [id, url]));
  const eligible = purpose === 'label' ? rows : rows.filter((r) => r.source === 'x' && urls.has(r.id));
  return shuffled(eligible, rng(seed)).slice(0, n).map((r) => purpose === 'verify'
    ? { id: r.id, url: urls.get(r.id), text: r.text, same_as_original: null }
    : { id: r.id, text: r.text, outcome: null, pattern: null, target_outcome: null, target_pattern: null });
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const args = parseArgs(process.argv.slice(2), { purpose: 'label', n: 200, seed: 1, source: '', partition: 'all', 'data-dir': 'data/observation' });
  const dir = args['data-dir'];
  let rows = readJsonl(`${dir}/utterances.jsonl`);
  if (args.source) rows = rows.filter((r) => r.source === args.source);
  const links = args.purpose === 'verify' ? readJsonl(`${dir}/verify-map.jsonl`) : [];
  const picked = sampleRows(observationPartition(rows, args.partition, args.seed), links, args);
  const out = `${dir}/sample.${args.purpose}.jsonl`;
  writeText(out, picked.map((r) => JSON.stringify(r) + '\n').join(''));
  console.log(`${picked.length} 件を ${out} に書いた`);
}
