#!/usr/bin/env node
// 発言 1 件ごとの判定を書き出す。--judge lexicon (語彙・決定的) / llm (OpenAI 互換、既定は Grok)。
// LLM には本文だけを渡す (投稿者・集団・推薦かどうか・場は渡さない)。
import { fileURLToPath } from 'node:url';
import { appendJsonl, readJsonl, parseArgs } from './lib/io.mjs';
import { classify, loadMarkers, OUTCOMES, PATTERNS } from './lib/classify.mjs';
import { llmConfig, chat, extractJson } from './lib/llm.mjs';
import { observationPartition } from './lib/partition.mjs';

export const PROMPT_VERSION = 'judge-2026-12-01.2';
export const SYSTEM = `あなたは文章の言い回しを分類する判定者です。日本語の短い文章が番号つきで渡されます。
各文章について、書き手の言い回しに次の型の手がかりがあるかを 2 つの軸で判定してください。好き・嫌い、褒めている・けなしているでは決めないこと。
手がかりがはっきり無ければ none にしてください。迷ったら none です。

軸 outcome (結末の語り方):
- winner: 自分の目標を先に言い、失敗を次の手に言い換える (「次はこうする」「やり方は分かった」)
- non_winner: 基準を下げて納得する (「少なくとも」「〜だけまし」「値段なり」)
- loser: 仮定の後悔や負けを先に置く (「〜さえなければ」「〜していれば」「どうせ」)
- none

軸 pattern (事の進み方の語り方):
- until: 条件が揃うまで保留する (「〜するまでは」「〜してから」)
- after: 良いことの後に悪いことが来ると語る (「最初は良かったが、その後は悪化した」)
- never: 欲しいものは決して得られないと語る (「絶対に〜ない」「いつまでたっても」)
- always: 同じことが繰り返されると語る (「いつも」「毎回」「相変わらず」)
- almost: あと少しで届かないと語る (「あと一歩」「惜しい」「〜以外は完璧」)
- open_ended: 一つの目標や段階が終わった後に次をどう選ぶかを語る。次の目標を選ぶ場合、惰性で続ける場合、次を決められない場合を含む。
- none

分類の手がかりが指す対象を軸ごとに target_outcome と target_pattern に入れてください。
作品や対象物への評価は work、書き手自身の経験や行動は self、判別できない場合や分類が none の場合は null です。
出力は JSON 配列だけ。各要素は {"i": 番号, "outcome": ..., "pattern": ..., "target_outcome": ..., "target_pattern": ...}。渡した番号をすべて含めること。`;

export function validateLabels(labels, count) {
  if (!Array.isArray(labels) || labels.length !== count) throw new Error(`判定の件数が合わない (${labels?.length} / ${count})`);
  const byI = new Map();
  for (const l of labels) {
    if (!Number.isInteger(l.i) || l.i < 0 || l.i >= count || byI.has(l.i)) throw new Error(`番号が不正: ${l.i}`);
    if (![...OUTCOMES, 'none'].includes(l.outcome) || ![...PATTERNS, 'none'].includes(l.pattern)) throw new Error('分類が不正です');
    for (const axis of ['outcome', 'pattern']) {
      const field = 'target_' + axis;
      if (Object.hasOwn(l, field) && (![null, 'work', 'self'].includes(l[field]) || (l[axis] === 'none' && l[field] !== null))) {
        throw new Error(`${field} が不正です`);
      }
    }
    byI.set(l.i, l);
  }
  return byI;
}

async function main() {
  const args = parseArgs(process.argv.slice(2), { judge: 'lexicon', 'data-dir': 'data/observation', batch: 20, limit: 0, 'max-chars': 1500, partition: 'all', seed: 1 });
  if (!Number.isSafeInteger(args.batch) || args.batch < 1 || !Number.isSafeInteger(args['max-chars']) || args['max-chars'] < 1) {
    throw new Error('--batch と --max-chars には正の整数を指定してください');
  }
  const utterances = observationPartition(readJsonl(`${args['data-dir']}/utterances.jsonl`), args.partition, args.seed);
  if (!utterances.length) throw new Error('指定範囲の utterances.jsonl に発言がありません');
  if (args.judge === 'lexicon') {
    const markers = loadMarkers(fileURLToPath(new URL('./markers.ja.json', import.meta.url)));
    const out = `${args['data-dir']}/labels.lexicon.jsonl`;
    const done = new Set(readJsonl(out).map((r) => r.id));
    appendJsonl(out, utterances.filter((u) => !done.has(u.id)).map((u) => ({ id: u.id, judge: `lexicon:${markers.version}`, ...classify(u.text, markers) })));
    console.log(`語彙の判定を ${out} に書いた`);
    return;
  }
  if (args.judge !== 'llm') throw new Error('--judge は lexicon か llm');
  const cfg = llmConfig();
  const out = `${args['data-dir']}/labels.llm.jsonl`;
  const done = new Set(readJsonl(out).map((r) => r.id));
  let todo = utterances.filter((u) => !done.has(u.id));
  if (args.limit > 0) todo = todo.slice(0, args.limit);
  for (let i = 0; i < todo.length; i += args.batch) {
    const chunk = todo.slice(i, i + args.batch);
    const user = chunk.map((u, k) => `[${k}] ${String(u.text).replace(/\s+/g, ' ').slice(0, args['max-chars'])}`).join('\n');
    let byI;
    try { byI = validateLabels(extractJson(await chat(cfg, SYSTEM, user)), chunk.length); }
    catch (e) { console.warn(`${i}〜${i + chunk.length - 1} 件目: 判定を保存せず飛ばした (${e.message})`); continue; } // 形の合わない応答は埋めない
    appendJsonl(out, chunk.map((u, k) => {
      const { outcome, pattern, target_outcome, target_pattern } = byI.get(k);
      return { id: u.id, judge: `llm:${cfg.model}:${PROMPT_VERSION}`, outcome, pattern, target_outcome, target_pattern };
    }));
    console.log(`${Math.min(i + args.batch, todo.length)} / ${todo.length}`);
  }
}
if (process.argv[1] === fileURLToPath(import.meta.url)) main().catch((e) => { console.error(e.message); process.exit(1); });
