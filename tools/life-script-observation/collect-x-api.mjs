#!/usr/bin/env node
import { parseArgs } from './lib/io.mjs';
import { observationStore } from './lib/storage.mjs';
import { readAccounts, xRange } from './lib/x-accounts.mjs';
import { fetchXPosts } from './lib/x-api.mjs';

const args = parseArgs(process.argv.slice(2), {
  handles: '', from: '', to: '', 'max-results': 10, 'max-per-account': 10,
  'data-dir': 'data/observation', 'salt-file': '', 'verify-map': false,
});
const bearer = process.env.X_BEARER_TOKEN?.trim();
if (!bearer) throw new Error('X_BEARER_TOKEN がありません');
const range = xRange(args.from, args.to);
const accounts = readAccounts(args.handles);
const maxResults = args['max-results'], limit = args['max-per-account'];
if (!accounts.length || accounts.length > 3 || !Number.isInteger(maxResults) || maxResults < 10 || maxResults > 500
  || !Number.isSafeInteger(limit) || limit < 1) {
  throw new Error('公開アカウント 1〜3 件、--max-results 10〜500、--max-per-account 1 以上を指定してください');
}
const store = observationStore(args['data-dir'], { saltFile: args['salt-file'], verify: args['verify-map'] });
for (const account of accounts) {
  const posts = await fetchXPosts(account, range, { bearer, limit, maxResults });
  console.log(`X: 1 アカウントから ${store.append(posts)} 件を追加`);
}
