"use client";

import { useCallback, useEffect, useState } from "react";
import Link from "next/link";
import { apiGet, apiJson, getApiBase } from "@/lib/api";

type ProviderStatus = { configured: boolean; last_4: string | null };

type Providers = {
  gemini: ProviderStatus;
  elevenlabs: ProviderStatus;
  runpod: ProviderStatus;
  b2: ProviderStatus;
};

type GeminiTest = {
  ok?: boolean;
  configured?: boolean;
  model?: string;
  latency_ms?: number;
  preview?: string;
  error?: string;
  message?: string;
};

export default function SettingsPage() {
  const [providers, setProviders] = useState<Providers | null>(null);
  const [keyInput, setKeyInput] = useState("");
  const [status, setStatus] = useState<string | null>(null);
  const [test, setTest] = useState<GeminiTest | null>(null);
  const [err, setErr] = useState<string | null>(null);

  const load = useCallback(() => {
    setErr(null);
    apiGet<Providers>("/api/settings/providers")
      .then(setProviders)
      .catch((e) => setErr(String(e)));
  }, []);

  useEffect(() => {
    load();
  }, [load]);

  async function saveKey() {
    setStatus(null);
    setErr(null);
    try {
      await apiJson<ProviderStatus>("/api/settings/providers/gemini", {
        method: "POST",
        body: JSON.stringify({ api_key: keyInput }),
      });
      setKeyInput("");
      setStatus("API key stored in OS keyring. Raw key is not returned.");
      load();
    } catch (e) {
      setErr(String(e));
    }
  }

  async function removeKey() {
    setStatus(null);
    setErr(null);
    try {
      await apiJson<ProviderStatus>("/api/settings/providers/gemini", {
        method: "DELETE",
      });
      setStatus("Key removed from keyring.");
      load();
    } catch (e) {
      setErr(String(e));
    }
  }

  async function runTest() {
    setTest(null);
    setErr(null);
    try {
      const t = await apiGet<GeminiTest>("/api/settings/providers/gemini/test");
      setTest(t);
    } catch (e) {
      setErr(String(e));
    }
  }

  return (
    <div className="min-h-screen bg-zinc-950 text-zinc-100 p-8 max-w-2xl mx-auto">
      <p className="text-sm text-zinc-500 mb-4">
        API: <code className="text-zinc-300">{getApiBase()}</code>
      </p>
      <h1 className="text-2xl font-semibold mb-2">Settings</h1>
      <p className="text-zinc-400 text-sm mb-8">
        API keys are stored in the system keyring on this machine. The browser
        never receives the full key — only whether one is set and the last 4
        characters.
      </p>

      <div className="space-y-8">
        <section>
          <h2 className="text-lg font-medium text-zinc-200 mb-3">Google Gemini</h2>
          <p className="text-sm text-zinc-500 mb-2">
            Status:{" "}
            {providers ? (
              <span>
                {providers.gemini.configured ? (
                  <span className="text-emerald-400">configured</span>
                ) : (
                  <span className="text-amber-400">not set</span>
                )}
                {providers.gemini.last_4 ? (
                  <span className="ml-2">
                    (…{providers.gemini.last_4})
                  </span>
                ) : null}
              </span>
            ) : (
              "…"
            )}
          </p>
          <div className="flex flex-col gap-2 sm:flex-row sm:items-end">
            <div className="flex-1">
              <label className="text-xs text-zinc-500 block mb-1">New API key</label>
              <input
                type="password"
                value={keyInput}
                onChange={(e) => setKeyInput(e.target.value)}
                className="w-full rounded-md bg-zinc-900 border border-zinc-800 px-3 py-2 text-sm font-mono"
                autoComplete="off"
                placeholder="AIza…"
              />
            </div>
            <button
              type="button"
              onClick={saveKey}
              className="rounded-md bg-zinc-100 text-zinc-900 px-4 py-2 text-sm font-medium hover:bg-white"
            >
              Save to keyring
            </button>
            <button
              type="button"
              onClick={removeKey}
              className="rounded-md border border-zinc-700 px-4 py-2 text-sm text-zinc-300 hover:border-zinc-500"
            >
              Remove
            </button>
          </div>
          <div className="mt-3">
            <button
              type="button"
              onClick={runTest}
              className="rounded-md bg-sky-600 px-4 py-2 text-sm text-white hover:bg-sky-500"
            >
              Test connection
            </button>
          </div>
          {status && <p className="text-sm text-emerald-400 mt-2">{status}</p>}
          {test && (
            <pre className="text-xs text-zinc-400 mt-3 p-3 rounded-md bg-zinc-900/80 overflow-x-auto">
              {JSON.stringify(test, null, 2)}
            </pre>
          )}
        </section>
      </div>

      {err && (
        <p className="text-sm text-red-400 mt-6" role="alert">
          {err}
        </p>
      )}

      <p className="text-sm text-zinc-500 mt-12">
        <Link className="text-sky-400 hover:underline" href="/">
          ← Home
        </Link>
      </p>
    </div>
  );
}
