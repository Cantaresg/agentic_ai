# Doc Studio (documentary_studio_app)

Phase 1 scaffold: FastAPI + SQLModel backend and Next.js 15 frontend at the repo root.

| Path | Purpose |
| --- | --- |
| `backend/` | FastAPI, SQLite, keyring-backed secrets, Gemini test endpoint |
| `frontend/` | Next.js App Router, Settings UI (key never exposed to browser) |
| `.cursor/plans/documentary_studio_app_2f165bbe.plan.md` | Full architecture plan |

## Run locally

**Terminal 1 — API**

```powershell
cd d:\agentic_ai\backend
uv run uvicorn docstudio.main:app --host 127.0.0.1 --port 8765 --reload
```

**Terminal 2 — UI**

```powershell
cd d:\agentic_ai\frontend
npm run dev
```

Open [http://localhost:3000](http://localhost:3000) → **Settings** → save a Gemini API key (stored in Windows Credential Manager) → **Test connection**.

The UI only ever sees `{ configured, last_4 }` from the API, not the raw key.

## Next steps (Phase 1 remainder)

- Researcher / Narrator / Critic / Director chat routes and `ResearchDossier` persistence
- PDF/MD reference ingestion
- Pydantic-enforced Gem calls with repair-retry
