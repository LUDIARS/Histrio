# Histrio

Histrio は Concordia と Discutere が共用する C++23 のペルソナ・会話サービスです。SQLite で人格と脚本を管理し、決定的な判断処理で会話操作を選びます。発話の描画にはローカルの Claude CLI を使います。

- [ペルソナ・会話エンジン](spec/feature/persona-chat-engine.md)
- [ロールモデル](spec/feature/role-model-engine.md)
- [人生脚本と OK 牧場](spec/feature/virtual-persona-life-script.md)
- [経験エンジン](spec/feature/experience-opinion-engine.md): 人生脚本を使わない、もう 1 つの人格・意見形成

## ビルドと検証

Windows では VS2026、MSVC 14.52、CMake 4.2 以上、OpenSSL 3 を使います。Lorica は Discutere の互換版 `5e8281b0e60fa16f814e16eaa620715937e8618d` を `LORICA_SOURCE_DIR` で指定するか、同版の CMake パッケージを用意します。

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -T version=14.52 -DLORICA_SOURCE_DIR=<Loricaの互換版checkout>
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

CMake が固定版の Lapilli、Boost、nlohmann/json、SQLite ソースを取得します。オフラインでは `FETCHCONTENT_SOURCE_DIR_LAPILLI`、`FETCHCONTENT_SOURCE_DIR_BOOST`、`FETCHCONTENT_SOURCE_DIR_JSON`、`FETCHCONTENT_SOURCE_DIR_SQLITE` に展開済みソースを指定できます。SQLite の配布アーカイブから C の amalgamation をコンパイルします。

テストは一時 SQLite DB、偽の描画クライアント、フィードの応答 fixture を使用します。

## 設定

- 実行ファイルは `build/bin/histrio-server.exe`。サービス catalog のポートを CMake の構成時に取り込み、IPv4 ループバックに bind します。`HISTRIO_PORT` で上書きできます。
- `HISTRIO_DB` は DB のパス。既定は Windows の `%LOCALAPPDATA%/Histrio/histrio.sqlite`、その他では `$XDG_STATE_HOME/Histrio/histrio.sqlite` または `~/.local/state/Histrio/histrio.sqlite` です。`HISTRIO_DATA_DIR` の既定は作業ディレクトリの `data` です。
- `HISTRIO_RENDER_MODEL` は描画モデルの役割名または明示的な CLI モデル指定。既定の役割は `haiku` です。`HISTRIO_CLAUDE_PATH` で実行ファイルを指定できます。
- 人格アンケートは `POST /v1/personas/:id/questionnaire` で実行し、`GET` で最新結果を参照できます。回答本体の取得には `HISTRIO_QUESTIONNAIRE_ADMIN_TOKEN` に対応する Bearer トークンが必要です。一括操作は `histrio-server rerun-questionnaires` です。[仮想人格のアンケート仕様](spec/feature/persona-life-script-questionnaire.md)
- `HISTRIO_CC_FEED_URL` と Vault から渡す `HISTRIO_CC_FEED_TOKEN` を揃えると、Cc フィードを購読します。`HISTRIO_RULES_DISABLED=1` でルールを無効化できます。
- HTTP の Host はループバック名と `LUDIARS_ALLOWED_HOSTS` を許可します。ブラウザーの Origin 付きリクエストは拒否します。

Cc フィードはループバックの設定済み URL に `GET` と Bearer トークンを送ります。JSON の `cursor` と `events` を受け、次回の `cursor` をクエリに付けます。各イベントには `type` と任意の `active_session_count` が入ります。Cc 側のモジュール実装時にこの接続仕様を照合してください。

## API

人格として登録してよいのは、Histrio で定義する型 (テンプレート) の人格、Steam でレビューを多く書いている利用者、Concordia のチャット人格だけです。Discutere が議論ごとに作る使い捨ての議論者は人格として登録せず、Discutere 側の議論者テンプレートを経由します (neco 2026-11-24「Diの議論者はワンオフで作られた人格なので人格として扱うには不適切」)。

各 API の namespace はクエリ `?namespace=cc`、`di` または `shared` で指定します。既定は `shared`。人格・脚本は同じ namespace の値を優先し、なければ `shared` を参照します。

| メソッドとパス | 入出力 |
| --- | --- |
| `GET /health` | `{"status":"ok"}` |
| `GET /v1/personas` | 人格一覧 |
| `POST /v1/personas` | `id` をキーに更新。任意の `seed`、`signals`、`script_pattern_id`、声色などを受け取る。`opinion_engine: "experience"` と `episodes` で経験エンジンを選ぶ。`standpoint: "player"` で遊び手の人格になる (既定は作り手 `maker`) |
| `DELETE /v1/personas/:id` | 指定 namespace の人格と、そのプロフィール・アンケート run・判断ログ・学習値を消す。`shared` の同名人格は残る。アンケート実行中は 409、無ければ 404 |
| `GET /v1/personas/:id/profile` | `script_pattern_id`、版・表示名、エゴグラムなど |
| `GET /v1/personas/:id/learning` | 現在版のロール重みと反応表の補正値。経験エンジンの人格では関心の補正値 |
| `POST /v1/personas/:id/decide` | `messages`、任意の `event`、`situation`、`topic` を受け取り、根拠と判断 ID を保存。`incremental: true` は同じ話題の新規メッセージだけを渡す。経験エンジンの人格には、メッセージごとに `claims` (論点) を付けられる |
| `POST /v1/evaluate` | 人格の束 × 施策の束の賛否と理由を返す。人格は `seed` か `episodes`、施策は `claims` で渡す。登録も記録もしない |
| `GET /v1/concerns/:standpoint` | その立場の関心の一覧 (id・表示名・意味) と、論点の重さの一覧 |
| `POST /v1/render` | `persona_id`、`intent`、`context` と任意の `decision_id` から発話を 1 件描画。`skipped` は静観または描画不可を表す |
| `GET /v1/decisions/:id` | 判断の根拠・版・学習履歴 |
| `POST /v1/decisions/:id/feedback` | 一意な `id` と `kind` を受け、上限付きで学習 |
| `GET /v1/rules` / `PUT /v1/rules` | `rules` 配列と任意の `role_matrix`。違反を決定的に拒否 |
| `GET /v1/script-patterns` / `PUT /v1/script-patterns` | カタログを取得。更新は `version` と `patterns` を渡し、既存版の変更は拒否 |

`histrio-server.exe import-cc <sqlite-file>` は明示指定した旧 DB を読み取り専用で開き、人格とフィードバックを `cc` に移行します。同じインポートをやり直しても既存の人格や履歴を上書きしません。
