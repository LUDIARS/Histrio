// 語彙の手がかり表による決定的な判定 (判定者 1)。LLM は使わない。
import { readFileSync } from 'node:fs';

export const OUTCOMES = ['winner', 'non_winner', 'loser'];
export const PATTERNS = ['until', 'after', 'never', 'always', 'almost', 'open_ended'];

export function loadMarkers(path) {
  const raw = JSON.parse(readFileSync(path, 'utf8'));
  const compile = (axis, ids) => Object.fromEntries(ids.map((id) => {
    if (!Array.isArray(raw[axis]?.[id]) || raw[axis][id].length === 0) throw new Error(`手がかり表に ${axis}.${id} が無い`);
    return [id, raw[axis][id].map((src) => new RegExp(src, 'gu'))];
  }));
  return { version: raw.version, outcome: compile('outcome', OUTCOMES), pattern: compile('pattern', PATTERNS) };
}

function countHits(text, regexes) {
  const spans = regexes.flatMap((re) => {
    re.lastIndex = 0;
    return [...text.matchAll(re)].map((match) => [match.index, match.index + match[0].length]);
  }).sort(([a], [b]) => a - b);
  let hits = 0, coveredUntil = -1;
  for (const [start, end] of spans) {
    if (start >= coveredUntil) hits++;
    coveredUntil = Math.max(coveredUntil, end);
  }
  return hits;
}

// 一致数が最も多い分類を返す。0 件・同数の首位は none。
function pick(text, table) {
  let best = 'none', bestN = 0, tie = false;
  for (const [id, regexes] of Object.entries(table)) {
    const n = countHits(text, regexes);
    if (n > bestN) { best = id; bestN = n; tie = false; } else if (n === bestN && n > 0) tie = true;
  }
  return tie ? 'none' : best;
}

export function classify(text, markers) {
  const t = String(text ?? '').normalize('NFKC');
  return { outcome: pick(t, markers.outcome), pattern: pick(t, markers.pattern) };
}
