import { readFileSync, writeFileSync, appendFileSync, existsSync, mkdirSync } from 'node:fs';
import { dirname } from 'node:path';
import { createHmac, randomBytes } from 'node:crypto';

export function readJsonl(path) {
  if (!existsSync(path)) return [];
  return readFileSync(path, 'utf8').split('\n').filter((l) => l.trim()).map((l, i) => {
    try { return JSON.parse(l); } catch { throw new Error(`${path}:${i + 1} が JSON として読めない`); }
  });
}
export function appendJsonl(path, rows) {
  mkdirSync(dirname(path), { recursive: true });
  if (rows.length) appendFileSync(path, rows.map((r) => JSON.stringify(r)).join('\n') + '\n');
}
export function writeText(path, text) { mkdirSync(dirname(path), { recursive: true }); writeFileSync(path, text); }

// 投稿者 ID は保存の前に鍵付きハッシュへ置き換える。鍵はデータ置き場に 1 度だけ作り、リポには入れない。
export function authorHasher(dataDir, { saltFile, env = process.env } = {}) {
  const saltPath = saltFile || env.OBSERVE_SALT_FILE || `${dataDir}/.salt`;
  if (env.OBSERVE_SALT === undefined && !existsSync(saltPath)) {
    mkdirSync(dirname(saltPath), { recursive: true });
    try {
      writeFileSync(saltPath, randomBytes(32).toString('hex'), { mode: 0o600, flag: 'wx' });
    } catch (error) {
      if (error.code !== 'EEXIST') throw error;
    }
  }
  const salt = (env.OBSERVE_SALT ?? readFileSync(saltPath, 'utf8')).trim();
  if (!salt) throw new Error('観測用のハッシュ鍵が空です');
  return (id) => createHmac('sha256', salt).update(String(id)).digest('hex').slice(0, 16);
}

export function parseArgs(argv, spec) {
  const out = { ...spec };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (!a.startsWith('--')) throw new Error(`引数が読めない: ${a}`);
    const key = a.slice(2);
    if (!(key in spec)) throw new Error(`知らない引数: ${a}`);
    if (typeof spec[key] === 'boolean') out[key] = true;
    else {
      const value = argv[++i];
      if (value === undefined || value.startsWith('--')) throw new Error(`${a} に値が無い`);
      out[key] = typeof spec[key] === 'number' ? Number(value) : value;
    }
  }
  return out;
}
export const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
