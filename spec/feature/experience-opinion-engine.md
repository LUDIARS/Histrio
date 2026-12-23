---
type: feature
title: "経験エンジン — 経験から関心が育ち、論点との整合で意見が決まる仮想人格"
description: "人生脚本の型を使わない、もう 1 つの人格・意見形成エンジン。人格は「得をした / 痛い目を見た」経験の列から関心の強さとして育ち、意見は会話の論点と賛否が互いに合うところまで動いて決まる。人格ごとに選べ、選ばない人格の動きは変わらない。LLM は使わない。"
service: histrio
domain: chat-brain
tags:
  - persona
  - opinion-formation
  - constraint-satisfaction
  - heuristic
status: implemented
related:
  - feature/virtual-persona-life-script.md
  - feature/persona-chat-engine.md
  - plan/2026-12-22-opinion-engine-comparison.md
  - plan/2026-12-23-player-persona-comparison.md
  - plan/2026-12-02-structural-evaluation-rubric.md
updated: 2026-12-23
---

# 経験エンジン — 経験 × 論点の整合

## 0. ねらい (2026-12-22 neco 指示)

「人生脚本のパターン以外の人格/意見形成アルゴリズムを考案し、Histrioに入れ込んでいって。」

[人生脚本エンジン](virtual-persona-life-script.md) は、型の初期値に「提案」「リスク」などの語の数への反応を足して立場を作る。
この形には構造上の限界が 2 つある。

- **中身を見ない**: 語の特徴が同じなら、何の提案でも同じ立場になる。
- **理由を言えない**: 「反対」とは出せるが、何が引っかかっているかは型の名前以上に言えない。

経験エンジンはこの 2 点を変える。人生脚本エンジンは残し、人格ごとにどちらかを選ぶ。

前提として、実在の人の発言から人格を読み取る方向は使わない。12-01 の
[観測仮説](../plan/2026-12-01-life-script-observation-hypothesis.md) は、設計と実測の切り離しを neco の決定として記録し、
主張を「脚本を特定できる」から「分類を一貫して付けられる」へ下げている。本書の経験は、すべて作り手が架空の人物に書くか、
seed から選ぶ。**実在の人の投稿から経験を起こさない。**

## 1. 候補の比較

LLM の追加呼び出しなし・決定的・根拠を辿れる、という既存の原則を満たすかも見た。

| 案 | 意見の生まれ方・変わり方 | 人格が持つ状態 | 人生脚本より良い点 | 弱い点・費用 |
|---|---|---|---|---|
| **A. 経験 × 論点の整合 (採用)** | 論点の採否と賛否が、互いに合うところまで動く [1][2][3] | 経験の列、関心の強さ、話題ごとの論点と賛否 | 中身で割れる。理由と元の経験を言える | 論点の読み取りの質に左右される。計算は 1 決定あたり数十〜数百回の足し算 |
| B. 限られた記憶の論拠 | 覚えている論拠の平均。会った相手から論拠を 1 つもらい、古いものを忘れる [4] | 論拠の一覧と新しさ | 論拠の交換だけで集団が二極化する | 人格の違いが「何を聞いたか」だけになる。1 人では動かない |
| C. 近い意見への歩み寄り | 近い相手の意見の平均へ寄る。最初の意見への固執を混ぜる形もある [5] | 意見の数値、許容幅、固執の度合い | 集団の合意・分裂を少ない変数で出せる | 最初の意見がどこから来るかは説明しない |
| D. 証拠のため込み | 証拠を足し、境界を越えたら決める [6] | 境界の広さ、証拠の読み取りの良さ | 慎重・即断の違いと、決まるまでの長さを出せる | 二択の速さと正確さのモデルで、価値観の違いを持たない |
| E. 事例の思い出し | 似た過去の事例の結果から見込みを出す [7] | 状況・行動・結果の事例 | 使うほど育つ | 似ている度合いを測る状況の表現が要る。今の入力には無い |
| F. LLM の記憶の流れ | 観察・振り返り・計画を LLM が回す [8] | 自然文の記憶 | 一番豊か | LLM の呼び出しが増え、同じ入力で同じ結果にならない |

A を選んだ理由は、**意見がどこから来るか (経験) と、どう決まるか (整合) の両方を 1 つの仕組みで持ち、
LLM を増やさず、理由をそのまま言葉にできる**ため。B の「論拠を単位にする」考えは A に取り込んだ。
C は人格どうしが話すときの集団の動きなので、A の上に後から載せられる。今回は入れない。

A の組み合わせ方 (経験から求める強さと警戒を分けて作る、偏りから固さを出す) と係数は、この設計で置いたもので、
文献の式の写しではない。文献が支えるのは「論点と結論が互いに引き合う」「悪い出来事のほうが重い」という向きまで。

## 2. 人格形成 — 経験から関心へ

### 2.1 経験

経験は次の項目。`POST /v1/personas` の `episodes` に最大 32 件書く。

| 項目 | 値 |
|---|---|
| `concern` | 関心カタログの id |
| `outcome` | `gain` (得をした) / `loss` (痛い目を見た) |
| `intensity` | 0〜1 |
| `note` | 何があったか。任意、600 バイトまで。描画で「なぜそう思うか」の材料になる |
| `once` | `true` なら、一度で取り返しがつかなかった痛い目。任意、`loss` だけ。減らない不信 `scar` を残す (§2.4) |

書かない人格には、立場ごとの見本から seed で選ぶ。作り手は 24 件から 3〜5 件、遊び手は 52 件から 7〜10 件。
同じ seed からは同じ人格ができる。

### 2.2 立場と関心カタログ

人格は `standpoint` を持つ。`maker` (作り手、既定) か `player` (ゲームの遊び手)。立場ごとに関心カタログが違う。
同じ人格に両方の経験は混ぜない。書かない人格は作り手で、立場を足す前と 1 つも変わらない。

**作り手** (`data/concerns.json`): 早さ・納期 `speed` / 出来・品質 `quality` / 安全・壊れにくさ `safety` / 手間・費用 `cost` / 新しさ・挑戦 `novelty` /
慣れ・一貫性 `continuity` / 人・チームへの配慮 `people` / 遊び手の楽しさ・体験 `delight`。
語の手がかり・係数・経験の見本も同じファイルに置き、`version` を付ける。

**遊び手** (`data/concerns-player.json`): 上の 8 つの id を遊び手の言葉に読み替えて残し、5 つを足した 13 個。
足したのは 手応え・自分の腕で決まること `mastery` / 自分で選べること・自分のペース `autonomy` / 公平さ・納得 `fairness` /
参加できること `access` / 誇り・見てもらえること `standing`。何を指すかは `meaning` に書いてある。
足し方の根拠は[構造評価指針](../plan/2026-12-02-structural-evaluation-rubric.md)と、有能感・自律性・関係性が
遊びの楽しさを予測したという研究 [10] (要旨)。13 個という切り方は設計値。
見本は関心ごとに 得 2 件・痛い目 2 件で、すべて架空。係数は作り手と同じ。

- 同じ id でも立場で意味が違う。`speed` は作り手では納期、遊び手では待ち時間。
- 遊び手のカタログに語の手がかりは無い。遊び手に本文だけを渡すと「材料が無い」になるので、`claims` を付ける。
- 学習はカタログの版ごとに分かれる。

### 2.3 関心の強さと固さ

関心ごとに、良くなる話を求める強さ `seek` と、悪くなる話への警戒 `guard` を分けて持つ。

```
loss  = 1 - Π(1 - 0.65 × intensity)     痛い目
gain  = 1 - Π(1 - 0.45 × intensity)     得
guard = 1 - (1 - 0.2)(1 - loss)(1 - 0.5 × gain)
seek  = 1 - (1 - 0.2)(1 - gain)(1 - 0.5 × loss)
```

痛い目の率を高くするのは、悪い出来事のほうが重く働くという総説 [9] に合わせた向きで、値は設計値。

考えの固さ `rigidity` は、経験が少数の関心へ偏っているほど高い (0.15 + 0.7 × 偏り)。
幅広い経験を持つ人格は動きやすく、1 つのことで懲りた人格は動きにくい。固さを別に設定する欄は作らない。
seed から選んだ遊び手は経験の幅が広いので、固さは 0.22〜0.41 に収まる。固い遊び手が要るなら `episodes` を書く。

### 2.4 一度きりの裏切り

`once` の痛い目は、`guard` とは別に関心ごとの不信 `scar = 1 - Π(1 - intensity)` を残す。
学習の補正を掛けないので、日々の反応では減らない。使うのは普通でない損 (§3.4) を受けるときだけで、普通の論点の受け方は変えない。

## 3. 意見形成 — 論点との整合

### 3.1 論点

発言 1 件を「どの関心を・良くするか悪くするか・どれだけ強く」の組へ直す。

- 発言に `claims` があれば**それを使う**。例: `{"concern":"safety","direction":"harms","kind":"data"}`。
  `kind` は `data` / `example` / `assertion` (既定)、`strength` で 0〜1 を直接指定できる。
- 無ければ語の手がかりで読む。打ち消し・減る / 増える・現状への不満・言い切りの弱さ・問いを見分ける。
  **読み取れる割合は低い** (§7)。意見の質が要る呼び出し側は `claims` を付ける。
- 提案の語があれば、変わること自体への構えとして「新しさ +」「慣れ −」を弱く足す。

### 3.2 整合

論点 i ごとに 重み `w = 関心 × 証拠` と採用度 `a` を持ち、賛否 `x` と一緒に落ち着くまで動かす。

```
a_i = 0.5 + 0.5 × β × 向き_i × x                 賛否に合う論点ほど採る
x   → tanh(1.8 × Σ 向き_i × w_i × a_i + κ × 前の x)   採った論点と、これまでの自分の意見で決まる
β = 0.9 × (0.5 + 0.5 × rigidity),  κ = 0.6 × rigidity
```

- 発言ごとに 1 回落ち着かせる。続きから計算しても、最初から計算し直しても同じ値になる。
- 同じ論点の繰り返しは頭打ちになる。強い反論が重なれば、決まった意見も動く。
- 話の順番で結論が変わりうる。先に聞いた話へ寄るのは仕様で、人生脚本エンジンには無い性質。

### 3.3 立場 5 軸への写し

| 軸 | 値 |
|---|---|
| `support` | x |
| `act` | x × (1 − 迷い) − 0.3 × 迷い |
| `engage` | 1.2 × 利害の大きさ − 0.2 |
| `certainty` | \|x\| − 迷い |
| `focus` | 利害の大きさ × (人・遊び手に関わる理由の割合を −1〜1 にしたもの) |

迷いは、採った論点の良い側と悪い側の釣り合い (0〜1)。以後の象限・会話操作・ロール選択は人生脚本エンジンと同じ処理を使う。
押されたときの揺れ先は、固い人格 (`rigidity` ≥ 0.45) が建設的反論、それ以外は一歩引く側。
人間を否定・ラベリングしない規則、発話の検査はそのまま効く。

### 3.4 ほかの良い点と足し引きしない損

`claims` の損 (`harms`) には、重さ `severity` を付けられる。

| `severity` | 意味 | 例 |
|---|---|---|
| `ordinary` (既定) | 普通の良し悪し | 待ち時間が延びる |
| `exclusion` | 参加の機会が無くなる | 足切り、越えられない最初の壁 |
| `uncontrollable` | 他人や仕組みのせいで努力が無効になる | 連帯での失敗、誤判定 |
| `betrayal` | 一度で信頼を壊す | 補償の無い弱体化、無実の制裁 |

`ordinary` 以外は §3.2 の足し算に入れず、拒否 `refusal` として賛否の上限を下げる。

```
r = max(guard, scar) × 証拠                  採用度は掛けない (自分に都合よく軽く見られない)
refusal  = 1 - Π(1 - r)
position = min(全部を足した賛否, (1 - refusal) × 普通の論点だけの賛否 - refusal)
```

- `refusal` が 0.5 以上なら、良い点をいくら足しても賛成にならない。足し算だけの場合より甘くもならない。
- 重さの印を無視して全部を足した賛否は `lenient` に残す。`position` との差が、この仮定の効いた幅になる。
- `severity` を書かない論点の結果は変わらない。新しい係数は無い。
- 人が一部の価値を取引に乗せたがらないという知見 [11] (要旨) と指針 2 に合わせた向きで、式の形は設計値。

## 4. 学習

`feedback` は、意見を一番動かした関心を 1 つだけ強める / 弱める。上限は反応表の学習と同じ (1 日 ±0.1)。
書かれた経験は書き換えない。

## 5. 登録しない評価

`POST /v1/evaluate` は、人格の束 × 施策の束の全部の組について賛否と理由を返す。人格を登録せず、何も記録しない。
同じ要求と同じカタログなら、同じバイト列を返す。

```json
{"personas": [{"key": "a", "standpoint": "player", "seed": "s1"},
              {"key": "b", "standpoint": "player",
               "episodes": [{"concern": "access", "outcome": "loss", "intensity": 0.8}]}],
 "items": [{"key": "early-gate", "claims": [
   {"concern": "quality", "direction": "helps", "strength": 0.6},
   {"concern": "access", "direction": "harms", "strength": 0.8, "severity": "exclusion"}]}]}
```

- 応答の `results[人格][施策]` は `position` / `lenient` / `refusal` / `conflict` / `stake` と、理由 2 件まで。
  理由の `episode` は、その人格の経験の何番目か。書かれた経験は返さず、seed から選んだ経験だけを `personas[].episodes` に返す。
- `position` に「賛成寄り」などの言葉は付けない。境目は較正していない。
- `claims: []` は `undetermined`。「どちらでもない」とは別に数える。本文 (`text`) は受けない。
- `items[].one_sided` は、良い話か悪い話だけの施策の印。拒否はしない。
- 登録済みの人格は指せない。学習の補正に依ると、同じ要求が同じ結果にならないため。
- 上限は 人格 32・施策 32・組 512・施策 1 件の論点 16。1 か所でも不正なら全体を 400 にし、場所を `error` に書く。

`GET /v1/concerns/player` (または `maker`) は、呼び出し側が論点を書くための関心の一覧を返す。

## 6. API と互換

| 場所 | 変更 |
|---|---|
| `POST /v1/personas` | 任意の `opinion_engine` (`life-script` 既定 / `experience`)、`episodes`、`standpoint` (`maker` 既定 / `player`) |
| `GET /v1/personas/:id/profile` | 経験エンジンの人格だけ `opinion_engine` と `constitution` (経験・関心・固さ) が付く |
| `POST /v1/personas/:id/decide` | 経験エンジンの人格は `opinion` (賛否・迷い・論点・理由) が付き、`script_pattern_id` は `null` |
| `voice-brief` / `render` | 経験エンジンの人格は方針に `reasons` が付く |
| `GET /v1/personas/:id/learning` | 経験エンジンの人格は関心の補正値を返す |

- `opinion_engine` を指定しない人格の応答・記録・学習は変わらない。
- `standpoint` を書かない経験エンジンの人格も、`severity` を書かない論点の結果も、足す前と変わらない。
  `standpoint` / `scar` / `refusal` などの欄は、値があるときだけ出る。
- profile の `script_pattern_id` は経験エンジンの人格にも残す。Discutere がこの欄を必須で読むため。
  **Discutere は今、profile と脚本カタログだけを読むので、経験エンジンを選んでも Discutere の討論には反映されない。**
  反映するには Discutere が `decide` か `opinion` を読む変更が要る。
- 判断ログには、本文と話者を残さず、論点・関心・前回の意見を残す。記録だけから同じ意見を再計算できる。

## 7. 受け入れ基準

C++23 の `ctest` で確かめる (`tests/opinion.cpp`、`tests/evaluate.cpp`)。

- [x] 同じ seed から同じ経験と関心ができ、違う seed では変わる。
- [x] 同じ会話で、経験の違う 2 人格の賛否が逆になり、それぞれ別の理由を挙げる。
- [x] 続きからの計算と最初からの計算が一致し、記録から意見と立場を再現できる。
- [x] 記録に本文と話者が残らない。
- [x] 経験エンジンの意見は脚本の型を変えても変わらない。選ばない人格の記録に新しい欄が増えない。
- [x] 学習が上限を守り、経験を書き換えない。
- [x] 知らない関心・エンジン・範囲外の値を拒否する。
- [x] 遊び手のカタログは、関心ごとに 得 2 件・痛い目 2 件。2,000 個の seed で、どの関心も 40〜60% の人格が動く。
- [x] 立場を書かない人格に新しい欄が増えない。
- [x] `refusal` が 0.5 以上なら、良い点を 15 件足しても賛成にならない。`position` は `lenient` を超えない。
- [x] `scar` は学習で減らず、普通の論点の受け方を変えない。
- [x] 評価の入口は、登録して `decide` した賛否と同じ値を返す。100 回呼んでも、どの表の行数も変わらない。
- [x] 上限いっぱいの応答が 512 KB・JSON の要素 32,768 個に収まる。

2 つのエンジンを同じ会話で比べた結果、仕組みを外した実験、確かめていないことは
[比較](../plan/2026-12-22-opinion-engine-comparison.md) に、遊び手の人格の前後比較は
[遊び手の比較](../plan/2026-12-23-player-persona-comparison.md) に置く。

## 出典

2026-12-22 に各ページを開いて確かめた。[1] [7] [8] [9] は要旨まで。[2] は著者公開の Web 版の本文を読み、書誌は Crossref で確かめた。

1. Dalege, J. ほか (2016). Toward a formalized account of attitudes: The Causal Attitude Network (CAN) model. *Psychological Review*, 123(1), 2–22. doi:10.1037/a0039802 (要旨)。態度を、互いに影響し合う評価のネットワークと見る。
2. Thagard, P., & Verbeurgt, K. (1998). Coherence as constraint satisfaction. *Cognitive Science*, 22(1), 1–24. doi:10.1207/s15516709cog2201_1。引き合う要素・反発する要素の制約を満たす組を、活性の反復で求める。
3. Simon, D., Pham, L. B., Le, Q. A., & Holyoak, K. J. (2001). The emergence of coherence over the course of decision making. *JEP: Learning, Memory, and Cognition*, 27(5), 1250–1260. doi:10.1037/0278-7393.27.5.1250。決めていく途中で、結論に合う論点の評価が上がり、合わない論点の評価が下がる。複雑で割れる判断に限った話としている。
4. Mäs, M., & Flache, A. (2013). Differentiation without distancing. *PLoS ONE*, 8(11), e74516. doi:10.1371/journal.pone.0074516
5. Hegselmann, R., & Krause, U. (2002). Opinion dynamics and bounded confidence: models, analysis and simulation. *JASSS*, 5(3), 2. Friedkin–Johnsen 型の固執もこの論文の整理による。
6. Ratcliff, R., & McKoon, G. (2008). The diffusion decision model. *Neural Computation*, 20(4), 873–922. doi:10.1162/neco.2008.12-06-420
7. Gonzalez, C., Lerch, F. J., & Lebiere, C. (2003). Instance-based learning in dynamic decision making. *Cognitive Science*。
8. Park, J. S. ほか (2023). Generative Agents: Interactive Simulacra of Human Behavior. arXiv:2304.03442
9. Baumeister, R. F. ほか (2001). Bad is stronger than good. *Review of General Psychology*, 5(4), 323–370. (要旨)
10. Ryan, R. M., Rigby, C. S., & Przybylski, A. (2006). The motivational pull of video games: A self-determination theory approach. *Motivation and Emotion*, 30(4), 347–363. doi:10.1007/s11031-006-9051-8 (2026-12-23 に要旨)
11. Baron, J., & Spranca, M. (1997). Protected values. *Organizational Behavior and Human Decision Processes*, 70(1), 1–16. (2026-12-23 に RAND の書誌ページで要旨)
