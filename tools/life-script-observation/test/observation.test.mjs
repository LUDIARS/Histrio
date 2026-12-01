// 仕組みの検査。ここの文は検査用に作った文で、実際の発言ではない。数字は観測ではない。
import test from 'node:test';
import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import { mkdtempSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { classify, loadMarkers } from '../lib/classify.mjs';
import { cohenKappa, cramersV, splitHalfStability, transitionTest, metadataBaseline, rng } from '../lib/stats.mjs';
import { extractJson } from '../lib/llm.mjs';
import { validateLabels } from '../judge.mjs';
import { analyze } from '../analyze.mjs';
import { observationPartition } from '../lib/partition.mjs';
import { sampleRows } from '../sample.mjs';
import { readJsonl, authorHasher } from '../lib/io.mjs';
import { cleanObservation } from '../clean.mjs';
import { observationStore } from '../lib/storage.mjs';
import { fetchSteamReviews, steamRequest } from '../lib/steam-api.mjs';
import { fetchXPosts } from '../lib/x-api.mjs';
import { grokPosts, grokRequest } from '../lib/x-grok.mjs';
import { xRange } from '../lib/x-accounts.mjs';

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

test('汎用的なゲーム用語や肯定の否定形を手がかりにしない', () => {
  const negative = [
    'クロスプレイに対応。', 'ロストアイテムを戻した。', 'キャラロスは設定名。',
    '絶対に後悔しない。', '買って後悔しない。', '後悔はしていない。', '損しない。',
    'これさえあれば十分。', '雨のせいで延期した。', '結局この設定に落ち着いた。',
    '普通に面白い。一応設定した。', 'クリア後はその後の物語が始まる。',
    '後半でだんだん敵が増える。', '次回作を待っています。', '決して悪くない。',
  ];
  for (const text of negative) {
    assert.deepEqual(classify(text, markers), { outcome: 'none', pattern: 'none' }, text);
  }
  assert.equal(classify('絶対に手に入らない。', markers).pattern, 'never');
  assert.equal(classify('決して報われない。', markers).pattern, 'never');
  assert.equal(classify('買った直後はよかったが悪化した。', markers).pattern, 'after');
  assert.equal(classify('始めた当初はよかったのに。', markers).pattern, 'after');
  assert.equal(classify('終わってロスだ。', markers).pattern, 'open_ended');
});

test('重なる語彙の手がかりを一度だけ数える', () => {
  assert.equal(classify('またいつもの話。あと一歩。', markers).pattern, 'none');
  assert.equal(classify('直るまでは待つ。あと一歩。', markers).pattern, 'none');
  assert.equal(classify('私には向いてない。少なくとも。', markers).outcome, 'none');
  assert.equal(classify('またいつもの話。いつもそう。あと一歩。', markers).pattern, 'always');
});

test('応答冒頭のインライン引用を飛ばし JSON 内の文字列は維持する', () => {
  const text = '[[1]](https://example.test/x) 原文です。\n{"posts":[{"text":"[[2]](https://example.test/y)"}]}';
  assert.deepEqual(extractJson(text), { posts: [{ text: '[[2]](https://example.test/y)' }] });
  assert.throws(() => extractJson('[[1]](https://example.test/x)'), /JSON がありません/);
  const label = { i: 0, outcome: 'winner', pattern: 'none', target_outcome: 'self', target_pattern: null };
  assert.equal(validateLabels([label], 1).get(0).target_outcome, 'self');
  assert.throws(() => validateLabels([{ ...label, target_pattern: 'work' }], 1));
});

test('対象割合は発言 ID ごとに一度だけ数え、軸別 target と旧 target を扱う', () => {
  const utterances = people(25, 4, () => null).map((r, i) => ({ ...r, id: String(i), source: 'steam', text: '例文' }));
  const human1 = utterances.map(({ id }, i) => ({
    id, outcome: 'winner', pattern: 'until', target_outcome: i < 60 ? 'work' : 'self', target_pattern: 'self',
  }));
  const human2 = human1.slice(0, 20).map(({ id }) => ({ id, outcome: 'winner', pattern: 'none', target: 'work' }));
  const result = analyze(utterances, { human1, human2 }, { primary: 'human1', iterations: 4 }).sources.steam.axes;
  assert.deepEqual(result.outcome.checks.target, { n: 100, work: 0.6, conflicts: 0 });
  assert.equal(result.outcome.verdicts.targetNotWorkPilot, '合格');
  assert.equal(result.outcome.verdicts.targetNotWork, '不合格');
  assert.deepEqual(result.pattern.checks.target, { n: 100, work: 0, conflicts: 0 });
  human2[0].target = 'self';
  const changed = analyze(utterances, { human1, human2 }, { primary: 'human1', iterations: 4 }).sources.steam.axes.outcome;
  assert.equal(changed.checks.target.conflicts, 1);
  assert.equal(changed.verdicts.targetNotWorkPilot, '測れていない');
  assert.deepEqual(sampleRows(utterances, [], { purpose: 'label', n: 1, seed: 1 })[0].target_pattern, null);
});

test('ラベル付与の不一致は kappaAll で検出し、定数 κ は測れていないとする', () => {
  const utterances = people(50, 12, () => null).map((r, i) => ({ ...r, id: String(i), source: 'steam', text: '例文' }));
  const human1 = utterances.map(({ id }, i) => ({ id, outcome: i % 2 ? 'winner' : 'loser', pattern: 'until' }));
  const human2 = human1.map((r, i) => i < 200 ? r : { ...r, outcome: 'none' });
  const axes = analyze(utterances, { human1, human2 }, { primary: 'human1', iterations: 0 }).sources.steam.axes;
  assert.equal(axes.outcome.kappa[0].kappaLabeled, 1);
  assert.ok(axes.outcome.kappa[0].kappaAll < 0.6);
  assert.equal(axes.outcome.verdicts.kappaHuman, '不合格');
  assert.equal(axes.pattern.kappa[0].kappaAll, null);
  assert.equal(axes.pattern.verdicts.kappaHuman, '測れていない');
  assert.equal(axes.pattern.checks.stability.gain, null);
  assert.equal(axes.pattern.verdicts.stability, '測れていない');
});

test('過疎セルはバックオフし、単一特徴による交絡も報告に残す', () => {
  const rows = Array.from({ length: 100 }, (_, i) => ({
    author: 'a' + i, label: i % 2 ? 'winner' : 'loser', polarity: i % 2 ? 'pos' : 'neg', group: 'g' + i, len: 0,
  }));
  const result = metadataBaseline(rows, 'label', ['polarity', 'group', 'len'], { authorKey: 'author' });
  assert.equal(result.models.polarity.pre, 1);
  assert.equal(result.models.backoff.pre, 1);
  assert.ok(result.models['polarity|group|len'].pre < result.pre);
  const development = observationPartition(rows, 'development', 5);
  const evaluation = new Set(observationPartition(rows, 'evaluation', 5).map((r) => r.author));
  assert.equal(development.length + evaluation.size, rows.length);
  assert.ok(development.every((r) => !evaluation.has(r.author)));
  assert.equal(observationPartition([...rows, { ...development[0] }], 'development', 5).length, development.length + 1);
});

test('X は指定した時期を優先して分割し時刻欠損を除く', () => {
  const rows = people(30, 7, (_, k) => k < 2 ? 'winner' : 'loser')
    .map((r, i) => ({ ...r, group: 'same', period: i % 7 < 2 ? 10 : 20 }));
  rows.push({ ...rows[0], author: 'missing', t: null });
  assert.equal(splitHalfStability(rows, { split: 'time', iterations: 10 }).rate, 0);
  const tie = [{ t: 1 }, { t: 1 }, { t: 1 }, { t: null }].map((r) => ({ ...r, author: 'a', group: 'g', label: 'winner' }));
  assert.equal(splitHalfStability(tie, { split: 'time' }).authors, 0);
  assert.equal(splitHalfStability(rows.map(({ period, ...row }) => row), { split: 'time', iterations: 10 }).authors, 30);
});

test('保存は内部連番と照合 URL を分け、再収集と clean を扱える', (t) => {
  const dir = mkdtempSync(join(tmpdir(), 'histrio-observe-'));
  t.after(() => rmSync(dir, { recursive: true, force: true }));
  const data = join(dir, 'dataset');
  const salt = join(dir, 'private', 'salt');
  const post = { source: 'x', externalId: '87654321', author: 'synthetic_handle', group: 'sample', t: 1,
    text: '作成した文。', url: 'https://x.com/i/status/87654321' };
  const store = observationStore(data, { saltFile: salt });
  const withVerify = observationStore(data, { saltFile: salt, verify: true });
  assert.equal(store.append([post, post]), 1);
  assert.deepEqual(readdirSync(data), ['utterances.jsonl']);
  assert.equal(withVerify.append([post, { ...post, externalId: '123456', url: 'https://x.com/i/status/123456' }]), 1);
  const rows = readJsonl(join(data, 'utterances.jsonl'));
  const links = readJsonl(join(data, 'verify-map.jsonl'));
  assert.deepEqual(rows.map((r) => r.id), ['u_000001', 'u_000002']);
  assert.equal(rows[0].author, rows[1].author);
  assert.doesNotMatch(JSON.stringify(rows), /synthetic_handle|87654321|x\.com/);
  assert.equal(links.length, 2);
  assert.equal(sampleRows(rows, links, { purpose: 'verify', n: 2, seed: 1 }).length, 2);
  assert.equal(authorHasher(data, { env: { OBSERVE_SALT: 'test' } })('abc'),
    authorHasher(dir, { env: { OBSERVE_SALT: 'test' } })('abc'));
  for (const name of ['.salt', 'sample.verify.jsonl', 'labels.human1.jsonl', 'report.md', 'report.json', 'unrelated.txt']) {
    writeFileSync(join(data, name), '');
  }
  assert.equal(cleanObservation(data).length, 5);
  assert.deepEqual(readdirSync(data), ['report.json', 'report.md', 'unrelated.txt']);
  assert.equal(cleanObservation(data).length, 0);
});

test('Steam WebAPI は新形式、推薦別カーソル、Retry-After をモックで扱う', async () => {
  const request = steamRequest(123, ['japanese', 'english'], { key: 'mock-key', cursor: 'a+b' });
  assert.equal(request.searchParams.get('key'), 'mock-key');
  assert.deepEqual(JSON.parse(request.searchParams.get('input_json')), {
    appid: 123, languages: ['japanese', 'english'], cursor: 'a+b', filter: 1, review_type: 0, purchase_type: 1, num_per_page: 100,
  });
  const calls = [], waits = [];
  const review = (id, voted_up) => ({ recommendationid: id, author: { steamid: 'mock' }, review: 'そのまま。', voted_up, timestamp_created: 20 });
  const posts = await fetchSteamReviews(123, ['japanese'], {
    limit: 5, balance: true, delay: 2, wait: async (value) => waits.push(value),
    fetchImpl: async (url) => {
      const input = JSON.parse(url.searchParams.get('input_json'));
      calls.push([input.review_type, input.cursor]);
      if (calls.length === 1) return new Response(null, { status: 429, headers: { 'Retry-After': '2' } });
      if (input.review_type === 1 && input.cursor === '*') {
        return new Response('{"response":{"reviews":[{"recommendationid":"1","author":{"steamid":76561198000000001},"review":"そのまま。","voted_up":true,"timestamp_created":20}],"cursor":"next"}}');
      }
      if (input.review_type === 1) return Response.json({ reviews: [review('2', true)] });
      return Response.json({ reviews: [review('3', false)] });
    },
  });
  assert.deepEqual(calls, [[1, '*'], [1, '*'], [1, 'next'], [2, '*']]);
  assert.deepEqual(waits, [2000, 2, 2]);
  assert.deepEqual(posts.map((r) => [r.polarity, r.t, r.text]), [['pos', 20, 'そのまま。'], ['neg', 20, 'そのまま。']]);
  assert.equal(posts[0].author, '76561198000000001');
});

test('X 公式 API は UTC 半開区間・ページング・長文・429 をモックで扱う', async () => {
  const range = xRange('2025-01-01', '2025-01-02'), calls = [], waits = [];
  const account = { handle: 'synthetic', group: 'g' };
  const posts = await fetchXPosts(account, range, {
    bearer: 'mock-bearer', limit: 2, maxResults: 10, wait: async (value) => waits.push(value),
    fetchImpl: async (url, options) => {
      assert.equal(options.headers.authorization, 'Bearer mock-bearer');
      assert.equal(url.searchParams.get('query'), 'from:synthetic -is:retweet');
      assert.equal(url.searchParams.get('start_time'), '2025-01-01T00:00:00.000Z');
      assert.equal(url.searchParams.get('end_time'), '2025-01-02T00:00:00.000Z');
      assert.equal(url.searchParams.get('max_results'), '10');
      calls.push(url.searchParams.get('next_token'));
      if (calls.length === 1) return new Response(null, { status: 429 });
      if (calls.length === 2) return Response.json({ data: [
        { id: '1', created_at: '2025-01-01T00:00:03.000Z', text: '短文', note_post: { text: ' 原文\n続き ' } },
        { id: '2', created_at: '2025-01-02T00:00:00.000Z', text: '範囲外' },
      ], meta: { next_token: 'ABC' } });
      return Response.json({ data: [{ id: '3', created_at: '2025-01-01T23:59:59.000Z', text: '末尾' }] });
    },
  });
  assert.deepEqual(calls, [null, null, 'ABC']);
  assert.deepEqual(waits, [1000]);
  assert.deepEqual(posts.map((post) => [post.externalId, post.text]), [['1', ' 原文\n続き '], ['3', '末尾']]);
  assert.equal(posts[0].t, range.start / 1000 + 3);
  assert.equal(posts[0].period, range.start / 1000);
});

test('Grok はサーバ側の引用 URL と期間が一致する投稿だけを採用する', () => {
  const range = xRange('2025-01-01', '2025-01-03');
  const next = xRange('2025-01-03', '2025-01-05');
  const req = grokRequest('mock', 'synthetic', range.start, range.end);
  assert.equal(req.text.format.type, 'json_schema');
  assert.equal(req.tools[0].to_date, '2025-01-02');
  assert.equal(grokRequest('mock', 'synthetic', next.start, next.end).tools[0].from_date, '2025-01-03');
  const status = (id) => 'https://x.com/synthetic/status/' + id;
  const posts = ['1', '2', '3', '4'].map((id) => ({ url: status(id), posted_at: id === '4' ? '2025-01-03' : '2025-01-02', text: '原文候補' }));
  const json = { citations: ['https://twitter.com/i/status/1', status('4')], output: [{ content: [{
    text: '[[1]](https://x.com/i/status/1) ' + JSON.stringify({ posts }),
    annotations: [{ type: 'url_citation', url: status('2') }, { type: 'url_citation', url: 'https://example.test/synthetic/status/3' }],
  }] }] };
  const account = { handle: 'synthetic', group: 'g' };
  assert.deepEqual(grokPosts(json, account, range).map((post) => post.externalId), ['1', '2']);
  assert.deepEqual(grokPosts(json, account, next).map((post) => post.externalId), ['4']);
});
