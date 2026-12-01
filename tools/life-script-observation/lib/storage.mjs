import { closeSync, mkdirSync, openSync, unlinkSync } from 'node:fs';
import { join } from 'node:path';
import { appendJsonl, authorHasher, readJsonl } from './io.mjs';
import { contract } from '../contract-runtime.mjs'; /* augur-inject:import:bbd1cee5 */
import augurContract_f4b1c6c5 from '../contracts/storage.mjs'; /* augur-inject:contract-predicate:6c8721cc */

export function observationRow(id, post, hash) {
  const { source, author, group, t, polarity, text, cohort, verbatim, period } = post;
  return { id, source, author: hash(source + ':author:' + author), group, t, polarity, text, cohort, verbatim, period,
    receipt: hash(source + ':post:' + post.externalId) };
}
// @ts-expect-error augur-inject
observationRow = contract(observationRow, { ...augurContract_f4b1c6c5, contractId: 'C-20', mode: 'observe', sample: 1, where: 'lib/storage.mjs:4', rule: 'contract-wrap', id: 'f4b1c6c5' }); /* augur-inject:contract-wrap:f4b1c6c5 */

export function observationStore(dir, { saltFile, verify = false } = {}) {
  const path = join(dir, 'utterances.jsonl');
  const hash = authorHasher(dir, { saltFile });
  const verifyPath = join(dir, 'verify-map.jsonl');
  const readExisting = () => {
    const existing = readJsonl(path);
    if (existing.some((row) => !/^u_\d{6,}$/.test(row.id) || !row.receipt || 'url' in row)) {
      throw new Error('旧形式の観測データです。新しい --data-dir を指定するか、集計済みのデータを observe:clean で削除してください');
    }
    return existing;
  };
  readExisting();
  mkdirSync(dir, { recursive: true });
  const lockPath = join(dir, '.observation.lock');
  return {
    append(posts) {
      const lock = openSync(lockPath, 'wx');
      try {
        const existing = readExisting();
        const ids = new Map(existing.map((row) => [row.receipt, row.id]));
        const verified = new Set(verify ? readJsonl(verifyPath).map((row) => row.id) : []);
        let sequence = existing.reduce((max, row) => Math.max(max, Number(row.id.slice(2))), 0);
        const rows = [], links = [];
        for (const post of posts) {
          const receipt = hash(post.source + ':post:' + post.externalId);
          if (!ids.has(receipt)) {
            const id = 'u_' + String(++sequence).padStart(6, '0');
            rows.push(observationRow(id, post, hash));
            ids.set(receipt, id);
          }
          const id = ids.get(receipt);
          if (verify && post.url && !verified.has(id)) {
            links.push({ id, url: post.url });
            verified.add(id);
          }
        }
        appendJsonl(path, rows);
        if (links.length) appendJsonl(verifyPath, links);
        return rows.length;
      } finally {
        closeSync(lock);
        unlinkSync(lockPath);
      }
    },
  };
}
