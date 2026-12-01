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
  const res = await fetchImpl(url, { method: 'POST', headers: { 'content-type': 'application/json', authorization: `Bearer ${apiKey}` }, body: JSON.stringify(body), signal: AbortSignal.timeout(timeoutMs) });
  const text = await res.text();
  if (!res.ok) throw new Error(`${url} が ${res.status} を返した: ${text.slice(0, 300)}`);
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
  const start = text.search(/[[{]/);
  if (start < 0) throw new Error('応答に JSON が無い');
  const open = text[start], close = open === '[' ? ']' : '}';
  let depth = 0, inStr = false, esc = false;
  for (let i = start; i < text.length; i++) {
    const c = text[i];
    if (inStr) { if (esc) esc = false; else if (c === '\\') esc = true; else if (c === '"') inStr = false; continue; }
    if (c === '"') inStr = true; else if (c === open) depth++; else if (c === close && --depth === 0) return JSON.parse(text.slice(start, i + 1));
  }
  throw new Error('応答の JSON が閉じていない');
}
