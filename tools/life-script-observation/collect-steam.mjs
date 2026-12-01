#!/usr/bin/env node
import { parseArgs, sleep } from './lib/io.mjs';
import { observationStore } from './lib/storage.mjs';
import { fetchSteamReviews } from './lib/steam-api.mjs';

const args = parseArgs(process.argv.slice(2), {
  apps: '', language: 'japanese', 'max-per-app': 1000, 'balance-polarity': false,
  'delay-ms': 1200, 'data-dir': 'data/observation', 'salt-file': '',
});
const apps = [...new Set(args.apps.split(',').filter(Boolean).map(Number))];
const languages = args.language.split(',').map((code) => code.trim()).filter(Boolean);
const limit = args['max-per-app'];
if (!apps.length || apps.some((id) => !Number.isInteger(id) || id < 1 || id > 0xffffffff)
  || !languages.length || !Number.isSafeInteger(limit) || limit < (args['balance-polarity'] ? 2 : 1)
  || !Number.isFinite(args['delay-ms']) || args['delay-ms'] < 0) {
  throw new Error('--apps、--language、--max-per-app、--delay-ms の値を確認してください');
}
const store = observationStore(args['data-dir'], { saltFile: args['salt-file'] });
for (const app of apps) {
  const posts = await fetchSteamReviews(app, languages, {
    limit, balance: args['balance-polarity'], key: process.env.STEAM_API_KEY, delay: args['delay-ms'], wait: sleep,
  });
  const added = store.append(posts);
  console.log(`app ${app}: ${posts.length} 件を選び、${added} 件を追加`);
  if (app !== apps.at(-1)) await sleep(args['delay-ms']);
}
