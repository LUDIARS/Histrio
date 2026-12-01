# 人生脚本の観測ツール

Steam のレビューと X の投稿に、人生脚本の分類 (結末の 3 分類・プロセスパターン 6 種) を**一貫して付けられるか**を測る。
仮説・合否の線・やらないことは [仮説書](../../spec/plan/2026-12-01-life-script-observation-hypothesis.md)、反証は
[レビュー](../../spec/plan/2026-12-01-life-script-observation-review-fable.md)。

- この道具が出すのは分類の付け方の一貫性で、**人の脚本を特定した証拠にはならない**。集団の差・移り方・世代の値は参考値で、合否を付けない。
- Node 22 以上。依存パッケージなし。Histrio のサーバ (C++) とは繋がっていない。
- 実測は本社 PC で行う。2026-12-01 時点で実データでは 1 度も動かしていない (テストは検査用に作った文だけ)。

## 取得の前に

仮説書 §7「取得の前に確かめること」を済ませる (X・xAI・Steam の規約、個人情報保護法、§1.4 の線)。

## データの置き場

`data/observation/` (git 管理外)。本文と、鍵付きハッシュに置き換えた投稿者 ID が入る。鍵は `.salt`。
集計が済んだら `report.md` / `report.json` 以外を消す。リポ・コミット・PR に書いてよいのは集計値だけ。

| ファイル | 中身 |
|---|---|
| `utterances.jsonl` | `{source, id, author (ハッシュ), group, t, polarity, text[, cohort, url]}` |
| `labels.<判定者>.jsonl` | `{id, outcome, pattern[, target]}`。判定者は `lexicon` / `llm` / `human1` / `human2` |
| `report.md` / `report.json` | 集計値だけ |

## 手順 (リポのルートで)

```powershell
# 1. Steam: 日本語レビューを 10 作品以上から (推薦・非推薦が偏らない作品を混ぜる)
npm run observe:steam -- --apps <appid,appid,...> --max-per-app 300

# 2. 語彙の判定 (LLM を使わない)
npm run observe:judge -- --judge lexicon

# 3. 集計 (ここで被覆率と「付随する値だけの予測」を見る。落ちたら止める)
npm run observe:analyze

# 4. 人の判定用の抜き取り。sample.label.jsonl を 2 人が別々に埋め、labels.human1.jsonl / labels.human2.jsonl として置く
#    outcome / pattern は分類の id か "none"、target は手がかりの言い回しが指す相手 ("work" = 作品 / "self" = 書き手自身)
npm run observe:sample -- --purpose label --n 1500

# 5. Grok の判定 (参考値)
$env:XAI_API_KEY = '<Vault から>'; $env:LLM_MODEL = '<使う Grok のモデル ID>'
npm run observe:judge -- --judge llm

# 6. X: handles.csv (handle,group[,cohort]) のアカウントごとに、期間を区切って Grok の x_search で取る
npm run observe:x -- --handles handles.csv --from 2026-01-01 --to 2026-12-01

# 7. X の本文が原文どおりかの抜き取り。sample.verify.jsonl の url を開いて照らし、合わない割合を記録する
npm run observe:sample -- --purpose verify --n 50
```

## Grok について

- 判定 (`--judge llm`) は OpenAI 互換の `chat/completions` を呼ぶ。既定の接続先は `https://api.x.ai/v1`。`LLM_BASE_URL` で変えられる。
  モデル ID は変わるので既定値を持たない (`LLM_MODEL` が無ければ止まる)。
- X の取得は xAI の Responses API の `x_search` ツール (`allowed_x_handles` / `from_date` / `to_date`) を使う。
  項目名は 2026-12-01 に検索結果の要約で確かめただけで、公式の文書の本文とは照らしていない。初回に 1 アカウントで試し、応答の形が違えば `collect-x-grok.mjs` の `responseText` と要求の本体を直す。
- `x_search` は検索結果をモデルが書き写して返す。**本文が原文どおりである保証が無く、条件に合う投稿が無いときに作った文を返すことがある**と報告されている。
  URL の無い行は捨てているが、それだけでは足りない。手順 7 の照合で合わない行が出たら、その取得分は使わない。
- LLM に渡すのは本文だけ (投稿者・集団・推薦かどうかは渡さない)。形の合わない応答は保存せずに飛ばす (無言で埋めない)。

## 合否の線

`analyze.mjs` の `LINES` (仮説書 §4.2 と同じ値)。変えるときは仮説書と一緒に、実測の前に変える。

## 検査

```powershell
npm run observe:test
```
