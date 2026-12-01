#!/usr/bin/env node
import { parseArgs, sleep } from './lib/io.mjs';
import { llmConfig, postJson } from './lib/llm.mjs';
import { observationStore } from './lib/storage.mjs';
import { readAccounts, xRange } from './lib/x-accounts.mjs';
import { grokPosts, grokRequest } from './lib/x-grok.mjs';

const args = parseArgs(process.argv.slice(2), {
  handles: '', from: '', to: '', 'window-days': 30, 'delay-ms': 1500,
  'data-dir': 'data/observation', 'salt-file': '', 'verify-map': false,
});
const cfg = llmConfig();
const range = xRange(args.from, args.to);
const days = args['window-days'];
if (!Number.isSafeInteger(days) || days < 1 || !Number.isFinite(args['delay-ms']) || args['delay-ms'] < 0) {
  throw new Error('--window-days と --delay-ms の値を確認してください');
}
const accounts = readAccounts(args.handles);
if (!accounts.length) throw new Error('handles にアカウントがありません');
const store = observationStore(args['data-dir'], { saltFile: args['salt-file'], verify: args['verify-map'] });
let requests = 0;
for (const account of accounts) {
  let added = 0;
  for (let start = range.start; start < range.end; start += days * 86_400_000) {
    if (requests++) await sleep(args['delay-ms']);
    const end = Math.min(start + days * 86_400_000, range.end);
    const json = await postJson(`${cfg.baseUrl}/responses`, cfg.apiKey, grokRequest(cfg.model, account.handle, start, end));
    added += store.append(grokPosts(json, account, { start, end, period: range.start }));
  }
  console.log(`Grok: 1 アカウントから ${added} 件を追加`);
}
