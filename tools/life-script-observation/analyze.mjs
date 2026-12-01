#!/usr/bin/env node
// 集計。書き出すのは集計値だけ (本文・投稿者 ID・人ごとの判定は書かない)。
// 合否の線は spec/plan/2026-12-01-life-script-observation-hypothesis.md §4.2 と同じ値を持つ。
import { readdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { readJsonl, parseArgs, writeText } from './lib/io.mjs';
import { OUTCOMES, PATTERNS } from './lib/classify.mjs';
import { cohenKappa, cramersVPermutation, splitHalfStability, transitionTest, metadataBaseline } from './lib/stats.mjs';
import { targetSummary } from './lib/target.mjs';
import { observationPartition } from './lib/partition.mjs';

export const LINES = {
  coverage: 0.15,          // 分類の付いた発言の割合
  classShare: 0.03,        // 分類ごとの下限 (全発言に対する割合)
  kappaHuman: 0.6,         // 人どうし (分類の付いた発言だけ)
  kappaHumanLexicon: 0.5,  // 人と語彙
  labeledForKappa: 200,    // κ を読むのに要る、両方が分類を付けた発言の数
  metadataPre: 0.3,        // 付随する値だけの予測の当たり (これ以上なら言い換え)
  stabilityRate: 0.6,      // 個人内の一致率
  stabilityGain: 0.1,      // 入れ替えた場合との差
  targetWorkPilot: 0.7,
  targetWork: 0.5,
  minGroup: 30,            // これより少ない集団は表に出さない
};

const lenBin = (text) => { const n = [...String(text)].length; return n < 50 ? 'short' : n < 200 ? 'mid' : 'long'; };
const round = (x) => (x === null || x === undefined ? null : Math.round(x * 1000) / 1000);

export function analyze(utterances, labelSets, { primary, iterations = 1000, seed = 1, partition = 'all' } = {}) {
  utterances = observationPartition(utterances, partition, seed);
  const byId = new Map(utterances.map((u) => [u.id, u]));
  const judges = Object.keys(labelSets);
  if (!labelSets[primary]) throw new Error(`主の判定 ${primary} の判定ファイルが無い`);
  const report = { generatedFrom: { utterances: utterances.length, judges, primary, partition }, lines: LINES, sources: {} };
  const sources = [...new Set(utterances.map((u) => u.source))].sort();
  for (const source of sources) {
    const inSource = (id) => byId.get(id)?.source === source;
    const total = utterances.filter((u) => u.source === source).length;
    const sec = { utterances: total, authors: new Set(utterances.filter((u) => u.source === source).map((u) => u.author)).size, axes: {} };
    for (const [axis, classes] of [['outcome', OUTCOMES], ['pattern', PATTERNS]]) {
      const ax = { coverage: {}, kappa: [], checks: {} };
      const rawKappas = [];
      for (const j of judges) {
        const rows = labelSets[j].filter((l) => inSource(l.id));
        const share = Object.fromEntries(classes.map((c) => [c, rows.length ? round(rows.filter((l) => l[axis] === c).length / rows.length) : null]));
        ax.coverage[j] = { judged: rows.length, coverage: rows.length ? round(rows.filter((l) => l[axis] !== 'none').length / rows.length) : null, share };
      }
      for (let a = 0; a < judges.length; a++) for (let b = a + 1; b < judges.length; b++) {
        const mb = new Map(labelSets[judges[b]].map((l) => [l.id, l[axis]]));
        const pairs = labelSets[judges[a]].filter((l) => inSource(l.id) && mb.has(l.id)).map((l) => [l[axis], mb.get(l.id)]);
        const both = pairs.filter(([x, y]) => x !== 'none' && y !== 'none');
        const all = cohenKappa(pairs), lab = cohenKappa(both);
        const raw = { a: judges[a], b: judges[b], shared: all.n, kappaAll: all.kappa, bothLabeled: lab.n, kappaLabeled: lab.kappa,
          readable: lab.n >= LINES.labeledForKappa && lab.kappa !== null && all.kappa !== null };
        rawKappas.push(raw);
        ax.kappa.push({ ...raw, kappaAll: round(raw.kappaAll), kappaLabeled: round(raw.kappaLabeled) });
      }
      // 主の判定で、分類の付いた発言だけを見る
      const rows = labelSets[primary].filter((l) => inSource(l.id) && l[axis] !== 'none').map((l) => {
        const u = byId.get(l.id);
        return { author: u.author, group: u.group, t: u.t, period: u.period, polarity: u.polarity ?? 'na', len: lenBin(u.text), cohort: u.cohort ?? null, label: l[axis] };
      });
      ax.labeled = rows.length;
      const base = metadataBaseline(rows, 'label', ['polarity', 'group', 'len'], { seed, authorKey: 'author' });
      ax.checks.metadataBaseline = { n: base.n, accuracy: round(base.accuracy), majority: round(base.majority), pre: round(base.pre),
        models: Object.fromEntries(Object.entries(base.models).map(([name, m]) => [name, { accuracy: round(m.accuracy), pre: round(m.pre) }])) };
      const pol = cramersVPermutation(rows.filter((r) => r.polarity !== 'na'), 'label', 'polarity', { iterations, seed });
      ax.checks.polarity = { n: pol.n, v: round(pol.v), p: round(pol.p) };
      const st = splitHalfStability(rows, { iterations, seed, strataKey: 'polarity', split: source === 'x' ? 'time' : 'group' });
      const gain = st.rate !== null && st.nullMean !== null ? st.rate - st.nullMean : null;
      ax.checks.stability = { authors: st.authors, rate: round(st.rate), shuffledWithinPolarity: round(st.nullMean), gain: round(gain), p: round(st.p) };
      const big = new Map(); for (const r of rows) big.set(r.group, (big.get(r.group) ?? 0) + 1);
      const grouped = rows.filter((r) => big.get(r.group) >= LINES.minGroup);
      const gv = cramersVPermutation(grouped, 'label', 'group', { iterations, seed, strataKey: 'polarity' });
      ax.checks.groups = { groups: new Set(grouped.map((r) => r.group)).size, n: gv.n, v: round(gv.v), shuffledWithinPolarity: round(gv.nullMean), p: round(gv.p) };
      const tr = transitionTest(rows.filter(({ t }) => Number.isFinite(t)), { iterations, seed });
      ax.checks.transitions = { pairs: tr.n, mutualInfo: round(tr.mutualInfo), shuffledWithinAuthor: round(tr.nullMean), p: round(tr.p), matrix: tr.matrix };
      const withCohort = rows.filter((r) => r.cohort);
      if (withCohort.length) { const cv = cramersVPermutation(withCohort, 'label', 'cohort', { iterations, seed, strataKey: 'group' }); ax.checks.cohort = { n: cv.n, v: round(cv.v), shuffledWithinGroup: round(cv.nullMean), p: round(cv.p) }; }
      // 言い回しの相手 (人が付けた target: "work" | "self")。分類の付いた発言のうち作品を指す割合。
      const targeted = judges.filter((j) => j.startsWith('human')).flatMap((j) => labelSets[j].filter((l) => inSource(l.id)));
      const target = targetSummary(targeted, axis);
      ax.checks.target = { ...target, work: round(target.work) };
      // 合否 (H1 / H2 の範囲だけ。集団・移り方・世代は参考値で、合否を付けない)
      const cov = ax.coverage[primary];
      const humans = rawKappas.filter((k) => k.a.startsWith('human') && k.b.startsWith('human'));
      const humanLex = rawKappas.filter((k) => [k.a, k.b].some((x) => x.startsWith('human')) && [k.a, k.b].includes('lexicon'));
      const verdict = (ok, measurable = true) => (!measurable ? '測れていない' : ok ? '合格' : '不合格');
      const kappaVerdict = (pairs, line) => verdict(pairs.every((k) => k.kappaLabeled >= line && k.kappaAll >= line),
        pairs.length > 0 && pairs.every((k) => k.readable));
      ax.verdicts = {
        coverage: verdict(cov.coverage >= LINES.coverage && classes.every((c) => cov.share[c] >= LINES.classShare), cov.judged > 0),
        kappaHuman: kappaVerdict(humans, LINES.kappaHuman),
        kappaHumanLexicon: kappaVerdict(humanLex, LINES.kappaHumanLexicon),
        notMetadata: verdict(base.pre < LINES.metadataPre, base.pre !== null),
        targetNotWorkPilot: verdict(target.work <= LINES.targetWorkPilot, target.n >= 100),
        targetNotWork: verdict(target.work < LINES.targetWork, target.n >= 100),
        stability: verdict(st.rate >= LINES.stabilityRate && gain >= LINES.stabilityGain, gain !== null && st.authors >= 30),
      };
      sec.axes[axis] = ax;
    }
    report.sources[source] = sec;
  }
  return report;
}

export function toMarkdown(r) {
  const out = ['# 人生脚本の観測 — 集計', '', `発言 ${r.generatedFrom.utterances} 件 / 判定者 ${r.generatedFrom.judges.join(', ')} / 主の判定 ${r.generatedFrom.primary}`, '',
    '集団の差・移り方・世代の差は参考値で、合否を付けない (仮説書 §7)。この集計は「分類を一貫して付けられるか」を見るもので、人の脚本を特定した証拠にはならない。', ''];
  for (const [source, sec] of Object.entries(r.sources)) {
    out.push(`## ${source} (発言 ${sec.utterances} 件 / 投稿者 ${sec.authors} 人)`, '');
    for (const [axis, ax] of Object.entries(sec.axes)) {
      out.push(`### 軸 ${axis}`, '', '| 項目 | 判定 |', '|---|---|', ...Object.entries(ax.verdicts).map(([k, v]) => `| ${k} | ${v} |`), '',
        '```json', JSON.stringify({ coverage: ax.coverage, kappa: ax.kappa, labeled: ax.labeled, checks: ax.checks }, null, 1), '```', '');
    }
  }
  return out.join('\n');
}

function main() {
  const args = parseArgs(process.argv.slice(2), { 'data-dir': 'data/observation', primary: 'lexicon', iterations: 1000, seed: 1, partition: 'all' });
  const dir = args['data-dir'];
  const utterances = readJsonl(`${dir}/utterances.jsonl`);
  const labelSets = {};
  for (const f of readdirSync(dir)) { const m = /^labels\.([a-z0-9_-]+)\.jsonl$/.exec(f); if (m) labelSets[m[1]] = readJsonl(`${dir}/${f}`); }
  const report = analyze(utterances, labelSets, args);
  writeText(`${dir}/report.json`, JSON.stringify(report, null, 2) + '\n');
  writeText(`${dir}/report.md`, toMarkdown(report));
  console.log(`${dir}/report.md と report.json に書いた`);
}
if (process.argv[1] === fileURLToPath(import.meta.url)) { try { main(); } catch (e) { console.error(e.message); process.exit(1); } }
