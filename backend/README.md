# Doc Studio — backend

Python 3.12+ with [uv](https://docs.astral.sh/uv/).

## Setup

```powershell
cd backend
uv sync
copy .env.example .env   # optional: set GEMINI_API_KEY for dev only
```

## Run

```powershell
uv run uvicorn docstudio.main:app --host 127.0.0.1 --port 8765 --reload
```

- Health: `GET http://127.0.0.1:8765/api/health`
- Gemini ping: `GET http://127.0.0.1:8765/api/health/gemini` (requires key in keyring or `.env`)
- Settings: `GET/POST/DELETE http://127.0.0.1:8765/api/settings/providers/...`
- Async Researcher jobs:
  - `POST /api/research-jobs/episodes/{episode_id}` enqueue
  - `GET /api/research-jobs/episodes/{episode_id}` list
  - `GET /api/research-jobs/{job_id}/events` append-only timeline/audit events
  - `POST /api/research-jobs/{job_id}/transition` move state (`queued -> running -> blocked_external -> ready_for_review -> approved -> superseded`)
  - `POST /api/research-jobs/dispatch` process due jobs (`queued|blocked_external`), applying retry backoff and emitting `ready_for_review` drafts

Dispatcher runs automatically in the API process (pipeline-first mode):
- `AUTO_DISPATCH_ENABLED=true|false`
- `AUTO_DISPATCH_INTERVAL_S=20`
- `AUTO_DISPATCH_BATCH_SIZE=3`

Concurrency hardening:
- Jobs are claimed with a short lease (`lease_owner`, `lease_expires_at`) before processing.
- Workers only process jobs they own.
- Lease is released on terminal/blocked states.
- Prevents double-processing when multiple dispatchers/processes run.
- Lease heartbeat renews during processing to avoid losing ownership on slow API calls.
- Stale `running` jobs with expired leases are auto-recovered to `blocked_external` and requeued.
- Startup reconciliation runs once on API boot:
  - recovers `running` jobs with expired/missing lease owner
  - normalizes `blocked_external` jobs missing `run_after`
  - emits audit events for every recovery/fix

Gemini rate-shaping:
- Process-local circuit breaker opens after repeated transient failures (429/502/503/504).
- While open, Gemini ping short-circuits fast with `error: circuit_open` and `retry_after_s`.
- Worker backoff honors circuit cooldown (`max(base_backoff, retry_after_s)`), reducing retry storms.

Fair scheduling:
- Dispatcher claim step uses round-robin by `episode_id` when selecting due jobs.
- Prevents one episode with many retries from starving other episodes.

Deterministic version lineage:
- Every research job gets an explicit `dossier_version` and `parent_job_id`.
- Enqueue with same `input_hash` dedupes active jobs and can reuse already-approved same-hash jobs.
- New distinct enqueue requests increment version deterministically (`latest + 1`) for the episode.

SQLite database: `backend/data/docstudio.db` (created on first run).
