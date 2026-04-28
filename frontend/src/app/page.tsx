import Link from "next/link";
import { getApiBase } from "@/lib/api";

export default function Home() {
  return (
    <div className="min-h-screen bg-zinc-950 text-zinc-100 flex flex-col items-center justify-center p-8">
      <h1 className="text-3xl font-semibold tracking-tight mb-2">Doc Studio</h1>
      <p className="text-zinc-400 text-center max-w-md mb-8">
        Generative film studio (Phase 1: API shell + keyring-backed Gemini).
      </p>
      <div className="flex gap-4 flex-wrap justify-center text-sm">
        <Link
          className="rounded-md bg-sky-600 text-white px-4 py-2 font-medium hover:bg-sky-500"
          href="/settings"
        >
          Settings
        </Link>
      </div>
      <p className="text-zinc-600 text-xs mt-10 font-mono">
        Backend: {getApiBase()}
      </p>
    </div>
  );
}
