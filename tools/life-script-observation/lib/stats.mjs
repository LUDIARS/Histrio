// 集計と検定。乱数は種つき (同じ入力・同じ種なら同じ結果)。

export function rng(seed) { // mulberry32
  let a = seed >>> 0;
  return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}
export function shuffled(arr, rand) {
  const a = arr.slice();
  for (let i = a.length - 1; i > 0; i--) { const j = Math.floor(rand() * (i + 1)); [a[i], a[j]] = [a[j], a[i]]; }
  return a;
}

export function cohenKappa(pairs) { // pairs: [a, b][]
  const n = pairs.length;
  if (n === 0) return { n: 0, kappa: null, agreement: null };
  const cats = [...new Set(pairs.flat())];
  const pa = Object.fromEntries(cats.map((c) => [c, 0])), pb = { ...pa };
  let agree = 0;
  for (const [a, b] of pairs) { pa[a]++; pb[b]++; if (a === b) agree++; }
  const po = agree / n;
  const pe = cats.reduce((s, c) => s + (pa[c] / n) * (pb[c] / n), 0);
  return { n, agreement: po, kappa: pe === 1 ? null : (po - pe) / (1 - pe) };
}

export function crossTab(rows, keyA, keyB) {
  const as = [...new Set(rows.map((r) => r[keyA]))].sort(), bs = [...new Set(rows.map((r) => r[keyB]))].sort();
  const table = Object.fromEntries(as.map((a) => [a, Object.fromEntries(bs.map((b) => [b, 0]))]));
  for (const r of rows) table[r[keyA]][r[keyB]]++;
  return { as, bs, table, n: rows.length };
}
export function cramersV(rows, keyA, keyB) {
  const { as, bs, table, n } = crossTab(rows, keyA, keyB);
  if (n === 0 || as.length < 2 || bs.length < 2) return { n, v: null, chi2: null, table };
  const ra = Object.fromEntries(as.map((a) => [a, bs.reduce((s, b) => s + table[a][b], 0)]));
  const cb = Object.fromEntries(bs.map((b) => [b, as.reduce((s, a) => s + table[a][b], 0)]));
  let chi2 = 0;
  for (const a of as) for (const b of bs) { const e = (ra[a] * cb[b]) / n; if (e > 0) chi2 += (table[a][b] - e) ** 2 / e; }
  return { n, chi2, v: Math.sqrt(chi2 / (n * (Math.min(as.length, bs.length) - 1))), table };
}
// keyB の値を (層の中で) 入れ替えたときの V と比べる。strataKey を渡すと層ごとに入れ替える。
export function cramersVPermutation(rows, keyA, keyB, { iterations = 1000, seed = 1, strataKey = null } = {}) {
  const observed = cramersV(rows, keyA, keyB);
  if (observed.v === null) return { ...observed, p: null, nullMean: null };
  const rand = rng(seed);
  const strata = new Map();
  rows.forEach((r, i) => { const k = strataKey ? r[strataKey] : ''; if (!strata.has(k)) strata.set(k, []); strata.get(k).push(i); });
  let ge = 0, sum = 0;
  for (let it = 0; it < iterations; it++) {
    const perm = rows.map((r) => ({ [keyA]: r[keyA], [keyB]: r[keyB] }));
    for (const idx of strata.values()) { const vals = shuffled(idx.map((i) => rows[i][keyB]), rand); idx.forEach((i, j) => { perm[i][keyB] = vals[j]; }); }
    const v = cramersV(perm, keyA, keyB).v ?? 0;
    sum += v; if (v >= observed.v) ge++;
  }
  return { ...observed, p: iterations ? (ge + 1) / (iterations + 1) : null, nullMean: iterations ? sum / iterations : null };
}

function mode(labels) {
  const c = new Map();
  for (const l of labels) c.set(l, (c.get(l) ?? 0) + 1);
  let best = null, bestN = 0, tie = false;
  for (const [l, n] of [...c].sort()) { if (n > bestN) { best = l; bestN = n; tie = false; } else if (n === bestN) tie = true; }
  return tie ? null : best;
}
// 個人内の安定。rows: {author, group, label}。同じ人の発言を 2 つに分け、最頻の分類が一致する割合。
// 集団 (Steam ならアプリ) が 2 つ以上ある人は集団ごとに分ける (同じ作品の話題で揃うのを避ける)。
function chronologicalHalves(items) {
  const sorted = items.filter(({ t }) => Number.isFinite(t)).sort((a, b) => a.t - b.t);
  const periods = [...new Set(sorted.map(({ period }) => period))];
  if (periods.length === 2 && periods.every(Number.isFinite)) {
    const first = Math.min(...periods);
    return [sorted.filter((item) => item.period === first), sorted.filter((item) => item.period !== first)];
  }
  const boundary = sorted[Math.floor(sorted.length / 2)]?.t;
  return [sorted.filter((item) => item.t < boundary), sorted.filter((item) => item.t >= boundary)];
}

function splitHalfRate(byAuthor, rand, minPerHalf, split) {
  let used = 0, same = 0;
  for (const items of byAuthor.values()) {
    const groups = [...new Set(items.map((x) => x.group))];
    let h1, h2;
    if (split === 'time' && groups.length === 1) {
      [h1, h2] = chronologicalHalves(items);
    } else if (groups.length >= 2) {
      const g1 = new Set(shuffled(groups, rand).filter((_, i) => i % 2 === 0));
      h1 = items.filter((x) => g1.has(x.group)); h2 = items.filter((x) => !g1.has(x.group));
    } else { const s = shuffled(items, rand); h1 = s.filter((_, i) => i % 2 === 0); h2 = s.filter((_, i) => i % 2 === 1); }
    if (h1.length < minPerHalf || h2.length < minPerHalf) continue;
    const m1 = mode(h1.map((x) => x.label)), m2 = mode(h2.map((x) => x.label));
    if (m1 === null || m2 === null) continue;
    used++; if (m1 === m2) same++;
  }
  return { authors: used, rate: used ? same / used : null };
}
// strataKey を渡すと、分類の入れ替えをその層 (極性など) の中だけで行う。極性の癖だけで揃う分を帰無側に含めるため。
export function splitHalfStability(rows, { minPerHalf = 2, iterations = 1000, seed = 1, strataKey = null, split = 'group' } = {}) {
  if (split === 'time') rows = rows.filter(({ t }) => Number.isFinite(t));
  const rand = rng(seed);
  const group = (rs) => { const m = new Map(); for (const r of rs) { if (!m.has(r.author)) m.set(r.author, []); m.get(r.author).push(r); } return m; };
  // 分け方の偶然を均すため、実測も 50 通りの分け方の平均を取る。
  let acc = 0, authors = Infinity, reps = 0;
  const byAuthor = group(rows);
  const repetitions = split === 'time' && [...byAuthor.values()].every((items) => items.every(({ group }) => group === items[0].group)) ? 1 : 50;
  for (let i = 0; i < repetitions; i++) {
    const r = splitHalfRate(byAuthor, rand, minPerHalf, split);
    authors = Math.min(authors, r.authors);
    if (r.rate !== null) { acc += r.rate; reps++; }
  }
  if (!reps) return { authors: 0, rate: null, nullMean: null, p: null };
  const rate = acc / reps;
  // 入れ替え: 分類を人の間で入れ替える (人ごとの件数と集団は保つ)。
  const strata = new Map();
  rows.forEach((r, i) => { const k = strataKey ? r[strataKey] : ''; if (!strata.has(k)) strata.set(k, []); strata.get(k).push(i); });
  let ge = 0, sum = 0, done = 0;
  for (let it = 0; it < iterations; it++) {
    const labels = rows.map((r) => r.label);
    for (const idx of strata.values()) { const vals = shuffled(idx.map((i) => rows[i].label), rand); idx.forEach((i, j) => { labels[i] = vals[j]; }); }
    const r = splitHalfRate(group(rows.map((x, i) => ({ ...x, label: labels[i] }))), rand, minPerHalf, split);
    if (r.rate === null) continue;
    done++; sum += r.rate; if (r.rate >= rate) ge++;
  }
  return { authors, rate, nullMean: done ? sum / done : null, p: done ? (ge + 1) / (done + 1) : null };
}

// 移り方。rows: {author, t, label}。同じ人の連続する 2 件の分類の組を数え、前後の相互情報量を
// 人の中で順番を入れ替えた場合と比べる。
function transitions(byAuthor) {
  const counts = new Map(); let n = 0;
  for (const items of byAuthor.values()) for (let i = 1; i < items.length; i++) { const k = `${items[i - 1].label}>${items[i].label}`; counts.set(k, (counts.get(k) ?? 0) + 1); n++; }
  return { counts, n };
}
function mutualInfo({ counts, n }) {
  if (!n) return null;
  const from = new Map(), to = new Map();
  for (const [k, c] of counts) { const [a, b] = k.split('>'); from.set(a, (from.get(a) ?? 0) + c); to.set(b, (to.get(b) ?? 0) + c); }
  let mi = 0;
  for (const [k, c] of counts) { const [a, b] = k.split('>'); mi += (c / n) * Math.log2((c * n) / (from.get(a) * to.get(b))); }
  return mi;
}
export function transitionTest(rows, { iterations = 1000, seed = 1 } = {}) {
  const by = new Map();
  for (const r of rows) { if (!by.has(r.author)) by.set(r.author, []); by.get(r.author).push(r); }
  for (const items of by.values()) items.sort((a, b) => a.t - b.t);
  const obs = transitions(by), mi = mutualInfo(obs);
  if (mi === null) return { n: 0, mutualInfo: null, p: null, nullMean: null, matrix: {} };
  const rand = rng(seed); let ge = 0, sum = 0;
  for (let it = 0; it < iterations; it++) {
    const perm = new Map([...by].map(([a, items]) => [a, shuffled(items, rand)]));
    const m = mutualInfo(transitions(perm)); sum += m; if (m >= mi) ge++;
  }
  return { n: obs.n, mutualInfo: mi, nullMean: iterations ? sum / iterations : null, p: iterations ? (ge + 1) / (iterations + 1) : null, matrix: Object.fromEntries([...obs.counts].sort()) };
}

// 本文を読まずに、付随する値 (極性・集団・文の長さ) だけで分類を当てる予測。
// 5 分割で、学習側のます (値の組) ごとの最頻の分類を当てはめる。無いますは全体の最頻。
// pre = (当たり − 最頻だけの当たり) / (1 − 最頻だけの当たり)。1 に近いほど、分類は付随する値の言い換え。
export function metadataBaseline(rows, labelKey, featureKeys, { folds = 5, seed = 1, authorKey = null } = {}) {
  const n = rows.length;
  const units = [...new Set(rows.map((row, i) => authorKey ? row[authorKey] : i))];
  if (n < folds * 2 || units.length < folds) return { n, accuracy: null, majority: null, pre: null, models: {} };
  const assignments = new Map(shuffled(units, rng(seed)).map((unit, i) => [unit, i % folds]));
  const foldOf = rows.map((row, i) => assignments.get(authorKey ? row[authorKey] : i));
  const top = (m) => [...m].sort((a, b) => b[1] - a[1] || (a[0] < b[0] ? -1 : 1))[0][0];
  const cell = (r, keys) => JSON.stringify(keys.map((k) => r[k]));
  const levels = featureKeys.map((_, i) => featureKeys.slice(0, featureKeys.length - i));
  const modelKeys = [...new Map([...levels, ...featureKeys.map((key) => [key])].map((keys) => [keys.join('|'), keys]))];
  const hits = Object.fromEntries([...modelKeys.map(([name]) => [name, 0]), ['backoff', 0]]);
  let hitMajor = 0;
  for (let f = 0; f < folds; f++) {
    const all = new Map(), models = new Map(modelKeys.map(([name]) => [name, new Map()]));
    for (const [i, row] of rows.entries()) {
      if (foldOf[i] === f) continue;
      const label = row[labelKey];
      all.set(label, (all.get(label) ?? 0) + 1);
      for (const [name, keys] of modelKeys) {
        const cells = models.get(name), key = cell(row, keys);
        if (!cells.has(key)) cells.set(key, new Map());
        const counts = cells.get(key);
        counts.set(label, (counts.get(label) ?? 0) + 1);
      }
    }
    const major = top(all);
    for (const [i, row] of rows.entries()) {
      if (foldOf[i] !== f) continue;
      const predictions = new Map(modelKeys.map(([name, keys]) => {
        const counts = models.get(name).get(cell(row, keys));
        return [name, counts ? top(counts) : null];
      }));
      const expected = row[labelKey];
      for (const [name, prediction] of predictions) if ((prediction ?? major) === expected) hits[name]++;
      const backoff = levels.find((keys) => {
        const counts = models.get(keys.join('|')).get(cell(row, keys));
        return counts && [...counts.values()].reduce((sum, count) => sum + count, 0) >= 2;
      })?.join('|');
      if ((predictions.get(backoff) ?? major) === expected) hits.backoff++;
      if (major === expected) hitMajor++;
    }
  }
  const majority = hitMajor / n;
  const models = Object.fromEntries(Object.entries(hits).map(([name, hit]) => {
    const accuracy = hit / n;
    return [name, { accuracy, pre: majority === 1 ? null : (accuracy - majority) / (1 - majority) }];
  }));
  const accuracy = Math.max(...Object.values(models).map((model) => model.accuracy));
  return { n, accuracy, majority, pre: majority === 1 ? null : (accuracy - majority) / (1 - majority), models };
}
