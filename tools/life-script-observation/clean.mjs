#!/usr/bin/env node
import { readdirSync, unlinkSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from './lib/io.mjs';

const INTERMEDIATE = /^(\.salt|utterances\.jsonl|verify-map\.jsonl|(?:labels|sample)\.[a-z0-9_-]+\.jsonl)$/;

export function cleanObservation(dir) {
  let entries;
  try {
    entries = readdirSync(dir, { withFileTypes: true });
  } catch (error) {
    if (error.code === 'ENOENT') return [];
    throw error;
  }
  const removed = [];
  for (const entry of entries) {
    if (!(entry.isFile() || entry.isSymbolicLink()) || !INTERMEDIATE.test(entry.name)) continue;
    unlinkSync(join(dir, entry.name));
    removed.push(entry.name);
  }
  return removed;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const args = parseArgs(process.argv.slice(2), { 'data-dir': 'data/observation' });
  console.log(`観測の中間ファイルを ${cleanObservation(args['data-dir']).length} 件削除しました`);
}
