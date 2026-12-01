import { readFileSync } from 'node:fs';

export function readAccounts(path) {
  const seen = new Set();
  return readFileSync(path, 'utf8').split(/\r?\n/)
    .map((line) => line.trim()).filter((line) => line && !line.startsWith('#'))
    .map((line, i) => {
      const [raw, group, cohort, extra] = line.split(',').map((field) => field.trim());
      const handle = raw.replace(/^@/, '').toLowerCase();
      if (!/^[a-z0-9_]{1,15}$/.test(handle) || !group || extra !== undefined || seen.has(handle)
        || group.replace(/^@/, '').toLowerCase() === handle) {
        throw new Error(`handles の ${i + 1} 件目を確認してください。集団にはハンドル以外の共通名を指定してください`);
      }
      seen.add(handle);
      return { handle, group, cohort: cohort || null };
    });
}

export function xRange(from, to) {
  const valid = (value) => /^\d{4}-\d{2}-\d{2}$/.test(value)
    && Number.isFinite(Date.parse(value)) && new Date(value).toISOString().startsWith(value);
  if (!valid(from) || !valid(to) || from >= to) throw new Error('--from と --to は昇順の UTC 日付 (YYYY-MM-DD) で指定してください');
  return { start: Date.parse(from), end: Date.parse(to) };
}
