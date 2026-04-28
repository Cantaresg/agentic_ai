/** Backend API base (no secrets; FastAPI is local). */

export function getApiBase(): string {
  return process.env.NEXT_PUBLIC_API_BASE ?? "http://127.0.0.1:8765";
}

export async function apiGet<T>(path: string): Promise<T> {
  const r = await fetch(`${getApiBase()}${path}`);
  if (!r.ok) {
    const body = await r.text();
    throw new Error(body || `${r.status} ${r.statusText}`);
  }
  return (await r.json()) as T;
}

export async function apiJson<T>(path: string, init: RequestInit): Promise<T> {
  const r = await fetch(`${getApiBase()}${path}`, {
    ...init,
    headers: { "Content-Type": "application/json", ...init.headers },
  });
  if (!r.ok) {
    const t = await r.text();
    throw new Error(t || `${r.status}`);
  }
  return (await r.json()) as T;
}
