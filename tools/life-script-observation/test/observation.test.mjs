// 仕組みの検査。ここの文は検査用に作った文で、実際の発言ではない。数字は観測ではない。
import test from 'node:test';
import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import { classify, loadMarkers } from '../lib/classify.mjs';
import { cohenKappa, cramersV, splitHalfStability, transitionTest, metadataBaseline, rng } from '../lib/stats.mjs';
import { extractJson } from '../lib/llm.mjs';
import { validateLabels } from '../judge.mjs';
import { analyze } from '../analyze.mjs';

const markers = loadMarkers(fileURLToPath(new URL('../markers.ja.json', import.meta.url)));

test('語彙の判定: 手がかりのある文に分類を付け、無い文は none', () => {
  assert.deepEqual(classify('負けたけどコツは分かった。次は勝つ。', markers), { outcome: 'winner', pattern: 'none' });
  assert.equal(classify('少なくとも値段なりには遊べる。', markers).outcome, 'non_winner');
  assert.equal(classify('どうせまた同じ結果だ。買わなければよかった。', markers).outcome, 'loser');
  assert.equal(classify('アップデートが来たら評価する。それまでは様子見。', markers).pattern, 'until');
  assert.equal(classify('序盤は良かったが後半は作業。', markers).pattern, 'after');
  assert.equal(classify('毎回こうなる。相変わらずだ。', markers).pattern, 'always');
  assert.equal(classify('あと一歩で名作。惜しい。', markers).pattern, 'almost');
  assert.equal(classify('クリアした後はやることがない。', markers).pattern, 'open_ended');
  assert.deepEqual(classify('グラフィックがきれい。', markers), { outcome: 'none', pattern: 'none' });
});
test('語彙の判定: 首位が同数なら none', () => {
  assert.equal(classify('少なくとも遊べる。どうせ飽きる。', markers).outcome, 'none');
});
test('κ: 完全一致は 1、独立なら 0 付近', () => {
  assert.equal(cohenKappa([['a', 'a'], ['b', 'b'], ['a', 'a'], ['b', 'b']]).kappa, 1);
  assert.equal(cohenKappa([['a', 'a'], ['a', 'b'], ['b', 'a'], ['b', 'b']]).kappa, 0);
});
test('クラメールの V: 完全な連関は 1、無関係は 0', () => {
  const dep = [...Array(20)].map((_, i) => ({ x: i % 2 ? 'p' : 'q', y: i % 2 ? 'u' : 'v' }));
  assert.ok(Math.abs(cramersV(dep, 'x', 'y').v - 1) < 1e-9);
  const ind = [...Array(40)].map((_, i) => ({ x: i % 2 ? 'p' : 'q', y: i % 4 < 2 ? 'u' : 'v' }));
  assert.ok(cramersV(ind, 'x', 'y').v < 1e-9);
});
function people(n, per, labelOf) {
  const rows = [];
  for (let a = 0; a < n; a++) for (let k = 0; k < per; k++) rows.push({ author: `a${a}`, group: `g${k % 3}`, t: k, polarity: 'pos', label: labelOf(a, k) });
  return rows;
}
test('個人内の安定: 人ごとに決まった分類なら入れ替えより高く、無作為なら変わらない', () => {
  const fixed = splitHalfStability(people(40, 8, (a) => ['x', 'y', 'z'][a % 3]), { iterations: 200 });
  assert.equal(fixed.rate, 1); assert.ok(fixed.p < 0.01); assert.ok(fixed.rate - fixed.nullMean > 0.3);
  const rand = rng(7);
  const noise = splitHalfStability(people(40, 8, () => ['x', 'y', 'z'][Math.floor(rand() * 3)]), { iterations: 200 });
  assert.ok(noise.p > 0.05);
});
test('移り方: 決まった順なら入れ替えより偏り、無作為なら偏らない', () => {
  const cyc = transitionTest(people(30, 9, (_, k) => ['x', 'y', 'z'][k % 3]), { iterations: 200 });
  assert.ok(cyc.p < 0.01);
  const rand = rng(3);
  const noise = transitionTest(people(30, 9, () => ['x', 'y', 'z'][Math.floor(rand() * 3)]), { iterations: 200 });
  assert.ok(noise.p > 0.05);
});
test('付随する値だけの予測: 極性で分類が決まるなら pre は 1 に近く、無関係なら 0 以下', () => {
  const tied = [...Array(200)].map((_, i) => ({ polarity: i % 2 ? 'pos' : 'neg', label: i % 2 ? 'winner' : 'loser' }));
  assert.ok(metadataBaseline(tied, 'label', ['polarity']).pre > 0.95);
  const rand = rng(5);
  const free = [...Array(400)].map((_, i) => ({ polarity: i % 2 ? 'pos' : 'neg', label: rand() < 0.5 ? 'winner' : 'loser' }));
  assert.ok(metadataBaseline(free, 'label', ['polarity']).pre < 0.15);
});
test('LLM の応答: 前後に文があっても JSON を取り出し、形の合わない判定は受け取らない', () => {
  assert.deepEqual(extractJson('はい。\n```json\n[{"i":0,"outcome":"none","pattern":"until"}]\n```'), [{ i: 0, outcome: 'none', pattern: 'until' }]);
  assert.throws(() => validateLabels([{ i: 0, outcome: 'none', pattern: 'until' }], 2));
  assert.throws(() => validateLabels([{ i: 0, outcome: 'sad', pattern: 'until' }], 1));
  assert.equal(validateLabels([{ i: 0, outcome: 'loser', pattern: 'none' }], 1).get(0).outcome, 'loser');
});
test('集計: 本文と投稿者を書き出さず、分類が極性の言い換えなら notMetadata を不合格にする', () => {
  const utterances = [], labels = [];
  for (let i = 0; i < 300; i++) {
    const neg = i % 2 === 0;
    utterances.push({ source: 'steam', id: `s${i}`, author: `secret-author-${i % 50}`, group: `g${i % 2}`, t: i, polarity: neg ? 'neg' : 'pos', text: `secret-text-${i}` });
    labels.push({ id: `s${i}`, outcome: neg ? 'loser' : 'winner', pattern: 'none' });
  }
  const report = analyze(utterances, { lexicon: labels }, { primary: 'lexicon', iterations: 50 });
  const json = JSON.stringify(report);
  assert.ok(!json.includes('secret-author') && !json.includes('secret-text'));
  assert.equal(report.sources.steam.axes.outcome.verdicts.notMetadata, '不合格');
  assert.equal(report.sources.steam.axes.outcome.verdicts.kappaHuman, '測れていない');
  assert.equal(report.sources.steam.axes.pattern.verdicts.coverage, '不合格');
});
