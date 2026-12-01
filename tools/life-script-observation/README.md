# 人生脚本の観測ツール

Steam のレビューと X の投稿に、人生脚本の分類 (結末の 3 分類・プロセスパターン 6 種) を**一貫して付けられるか**を測る。
仮説・合否の線・やらないことは [仮説書](../../spec/plan/2026-12-01-life-script-observation-hypothesis.md)、反証は
[Fable レビュー](../../spec/plan/2026-12-01-life-script-observation-review-fable.md) と [Neon レビュー](../../spec/plan/2026-12-01-life-script-observation-review-neon.md)。

- この道具が出すのは分類の付け方の一貫性で、**人の脚本を特定した証拠にはならない**。集団の差・移り方・世代の値は参考値で、合否を付けない。
- Node 22 以上。依存パッケージなし。Histrio のサーバ (C++) とは繋がっていない。
- 実測は本社 PC で行う。2026-12-01 時点で実データでは 1 度も動かしていない (テストは検査用に作った文だけ)。

## 取得の前に

仮説書 §7「取得の前に確かめること」を済ませる (X・xAI・Steam の規約、個人情報保護法、§1.4 の線)。

## データの置き場

既定は git 管理外の `data/observation/`。別の `--data-dir` を使う場合も git 管理外に作り、アクセスを制限する。Windows は ACL を設定する。
鍵は `OBSERVE_SALT`、収集コマンドの `--salt-file`、`OBSERVE_SALT_FILE`、データディレクトリの `.salt` の順で選ぶ。
継続収集では同じ鍵を使う。旧形式の観測データがある場合は新しいデータディレクトリを使う。原文には投稿者が書いたリンクなどが含まれうる。

| ファイル | 中身 |
|---|---|
| `utterances.jsonl` | 本文・内部連番 `u_000001`・投稿者と重複判定用の鍵付きハッシュ・集計用メタデータ |
| `verify-map.jsonl` | X の原文照合が必要な場合のみ `--verify-map` で作成。内部連番と照合 URL |
| `labels.<判定者>.jsonl` | `{id, outcome, pattern, target_outcome, target_pattern}`。旧 `target` も読み取り可能 |
| `report.md` / `report.json` | 集計値だけ |

## 手順 (リポのルートで)

```powershell
# 1. Steam: 日本語レビューを 10 作品以上から、推薦と非推薦を同数ずつ収集
npm run observe:steam -- --apps <appid,appid,...> --max-per-app 300 --balance-polarity

# 2. 開発用の語彙判定 (LLM を使わない)
npm run observe:judge -- --judge lexicon --partition development --seed 1

# 3. 開発用の被覆率と付随する値による予測を確認
npm run observe:analyze -- --partition development --seed 1

# 4. 人の判定用の抜き取り。sample.label.jsonl を 2 人が別々に埋め、labels.human1.jsonl / labels.human2.jsonl として置く
#    outcome / pattern は分類 ID または "none"。軸別 target は "work" (作品)、"self" (自分)、null (判定不能)
#    評価用データを開く前に語彙表と指示文の版を固定し、集計にも同じ partition と seed を使う
npm run observe:judge -- --judge lexicon --partition evaluation --seed 1
npm run observe:sample -- --purpose label --partition evaluation --seed 1 --n 1500
npm run observe:analyze -- --partition evaluation --seed 1

# 5. X の技術試行。公開 3 アカウントまで、同じリストで重ならない 2 時期を取得
npm run observe:x-api -- --handles handles.csv --from 2025-01-01 --to 2025-02-01 --max-results 10 --max-per-account 10
npm run observe:x-api -- --handles handles.csv --from 2025-08-01 --to 2025-09-01 --max-results 10 --max-per-account 10

# 6. --verify-map 付きで取得した X データの原文照合
npm run observe:sample -- --purpose verify --n 50

# 7. 最終集計後、他の観測コマンドを止めて既知の中間ファイルを削除
npm run observe:clean
```

Steam は `IUserReviewsService/GetAppReviews/v1/` を使う。`STEAM_API_KEY` は任意で、`--language japanese,english` のように複数言語を指定できる。均衡モードでは少ない極性に揃える。[Steamworks WebAPI](https://partner.steamgames.com/doc/webapi/IUserReviewsService)

X は `X_BEARER_TOKEN` を使う。`handles.csv` は見出しなしの `handle,group[,cohort]` 形式で git 管理外に置き、複数人で共有できる集団名を使う。範囲は UTC の開始日を含み、終了日を含まない。3 アカウントの試行は取得と時期分けの確認に使う。[X 公式 API](https://docs.x.com/x-api/posts/search-all-posts)

`observe:clean` はデータディレクトリ内の本文・判定・サンプル・照合表・既定鍵を削除する。別の場所に置いた鍵・対象リスト・判定用コピーは作業者が削除する。外部共有に使うのは集計値に限る。

## Grok について

- 判定 (`--judge llm`) は OpenAI 互換の `chat/completions` を呼ぶ。既定の接続先は `https://api.x.ai/v1`。`LLM_BASE_URL` で変えられる。
  参考判定で送信条件を確認した場合に限り、`XAI_API_KEY` (または `LLM_API_KEY`) と `LLM_MODEL` を設定し、本文を渡す。入力ファイルの投稿者・集団・極性のメタデータは渡さない。
- `observe:x` は Grok を使う既存コマンド。Responses API の `text.format` とサーバー側の URL 引用を使って投稿候補を絞る。原文照合するには `--verify-map` を指定し、`observe:sample -- --purpose verify` で本文を照合する。[構造化出力](https://docs.x.ai/developers/model-capabilities/text/structured-outputs)、[引用](https://docs.x.ai/developers/tools/citations)

## 合否の線

`analyze.mjs` の `LINES` (仮説書 §4.2 と同じ値)。変えるときは仮説書と一緒に、実測の前に変える。
開発中に語彙表・指示文の版を変えた場合は、旧版の判定を作業用ディレクトリから外してから判定をやり直す。

## 検査

```powershell
npm run observe:test
```
