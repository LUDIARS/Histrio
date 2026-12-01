// OpenAI 互換の chat/completions (既定は xAI の Grok)。モデル名は変わるので既定値を持たない。
export function llmConfig(env = process.env) {
  const baseUrl = (env.LLM_BASE_URL ?? 'https://api.x.ai/v1').replace(/\/+$/, '');
  const apiKey = env.LLM_API_KEY ?? env.XAI_API_KEY;
  const model = env.LLM_MODEL;
  if (!apiKey) throw new Error('LLM_API_KEY (または XAI_API_KEY) が無い');
  if (!model) throw new Error('LLM_MODEL が無い (例: 使っている Grok のモデル ID)');
  return { baseUrl, apiKey, model };
}
export async function postJson(url, apiKey, body, { timeoutMs = 300000, fetchImpl = fetch } = {}) {
  const res = await fetchImpl(url, { method: 'POST', redirect: 'error', headers: { 'content-type': 'application/json', authorization: `Bearer ${apiKey}` }, body: JSON.stringify(body), signal: AbortSignal.timeout(timeoutMs) });
  const text = await res.text();
  if (!res.ok) throw new Error(`${new URL(url).hostname} が HTTP ${res.status} を返しました`);
  return JSON.parse(text);
}
export async function chat(cfg, system, user, opts) {
  const json = await postJson(`${cfg.baseUrl}/chat/completions`, cfg.apiKey, { model: cfg.model, temperature: 0, messages: [{ role: 'system', content: system }, { role: 'user', content: user }] }, opts);
  const content = json?.choices?.[0]?.message?.content;
  if (typeof content !== 'string') throw new Error('応答に choices[0].message.content が無い');
  return content;
}
// 応答の文章から最初の JSON (配列かオブジェクト) を取り出す。
export function extractJson(text) {
  const leadingTokens = /\[\[\d+\]\]\([^\n)]*\)|[[{]/g;
  for (const match of text.matchAll(leadingTokens)) {
    if (match[0].length !== 1) continue;
    const start = match.index;
    const closing = [];
    let quoted = false, escaped = false;
    for (let i = start; i < text.length; i++) {
      const c = text[i];
      if (quoted) {
        if (escaped) escaped = false;
        else if (c === '\\') escaped = true;
        else if (c === '"') quoted = false;
        continue;
      }
      if (c === '"') quoted = true;
      else if (c === '[' || c === '{') closing.push(c === '[' ? ']' : '}');
      else if (c === ']' || c === '}') {
        if (closing.pop() !== c) break;
        if (closing.length === 0) {
          try { return JSON.parse(text.slice(start, i + 1)); }
          catch (error) { throw new Error('応答の JSON が不正です', { cause: error }); }
        }
      }
    }
    throw new Error('応答の JSON が閉じていません');
  }
  throw new Error('応答に JSON がありません');
}
