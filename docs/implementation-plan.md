# Implementation Plan

Phased delivery for a C++ client around **Stability Matrix + ComfyUI**, targeting **Z-Image-Turbo** (image) and **Wan2.2-T2V-1.3B** (video) with **ComfyUI-TeaCache** available in the graph.

Optional enhancement track: add **Kimi K2.6** as a prompt manager service before Comfy submission.

---

## Phase 1 — Environment and stack setup

**Objective**: A reproducible inference backend on the RTX 4060 laptop, with models and TeaCache installed, reachable over localhost.

1. **Install Stability Matrix** (latest stable you trust).
2. **Provision ComfyUI** through Matrix; confirm it starts and serves the default UI.
3. **ComfyUI Manager**: install and verify it loads.
4. **Custom nodes**: install **ComfyUI-TeaCache** via Manager; restart ComfyUI; confirm nodes appear in the UI (no import errors in console).
5. **Models** (Hugging Face):
   - Image: `Alibaba-PAI/Z-Image-Turbo` — download into the **checkpoint / diffusion_models** path your workflow expects (follow the node’s documentation for folder layout).
   - Video: `Wan-AI/Wan2.2-T2V-1.3B` — same: match ComfyUI folder conventions for Wan checkpoints.
6. **Sanity graphs**: In the ComfyUI UI, build minimal **image** and **video** graphs that run on your GPU without OOM; enable TeaCache where applicable for video.
7. **API export**: Save workflows in **API format** (prompt JSON) and store them as the canonical templates the C++ app will patch.
8. **Baseline measurements**: Note VRAM peak, seconds per iteration, and total time for a few resolutions—guides later tuning and queue policy.
9. **Optional prompt manager setup**: If using Kimi K2.6, create API credentials and confirm your machine can reach the endpoint over HTTPS.

**Exit criteria**: ComfyUI runs headless-friendly; API JSON files exist on disk; one image and one video generation succeed from the UI using the downloaded models. If Kimi is enabled, credentials are stored and connectivity is validated.

### Phase 1 status snapshot (current)

- **Status**: complete (baseline generation proven)
- **Image**: generation successful
- **Video**: generation successful with conservative settings (quality tuning deferred)
- **TeaCache**: currently disabled due to compatibility/import failures on latest stack

### Locked safe preset (rollback profile)

- **Model family**: Wan 2.1 T2V model + Wan 2.1 VAE (matched pair)
- **Text encoder node**: `WanVideoTextEncodeCached` / `Video Text Encode Cached_KJ (QQ)` (working in current workflow)
- **Resolution**: `640x480` (or `512x512` for faster debug)
- **Frames**: `16` for baseline (`8` for quick debug)
- **Steps**: `28` (debug: `20-24`)
- **CFG**: `6`
- **Seed policy**: fixed seed while debugging; vary seed after baseline stability is confirmed
- **LoRA policy**: optional/control LoRAs disabled (`strength=0`) until baseline quality is stable

---

## Phase 2 — C++ project skeleton

**Objective**: Buildable app, configuration, logging, no GPU logic.

1. Choose stack: **CMake** + **libcurl** + **JSON library** (e.g. nlohmann/json) + optional **spdlog**.
2. Implement `ConfigService` + `AppConfig` (URL, timeouts, template dir, output dir).
3. Implement `WorkflowRepository` loading `.json` templates.
4. Add a **smoke command**: `app.exe --ping` → GET `/system_stats` or lightweight endpoint you prefer.
5. Add prompt provider config schema (`enabled`, provider name, endpoint, model, timeout, API key env var).

**Exit criteria**: Release/Debug builds on Windows; config file read; logs show ping success/failure clearly.

---

## Phase 3 — ComfyClient (HTTP core)

**Objective**: Submit jobs and retrieve outputs reliably.

1. Implement `POST /prompt` with generated client id if you use queues.
2. Poll `GET /history/{prompt_id}` (or the pattern your Comfy version uses) until terminal state.
3. Download binaries via `/view` (or equivalent) given filenames returned in history.
4. Map HTTP errors and malformed JSON to typed results (`Success`, `TransientFailure`, `FatalFailure`).

**Exit criteria**: From CLI, submit a fixed template with a known seed; output file appears on disk under `ArtifactStore`.

---

## Phase 4 — Workflow patching and product flow

**Objective**: User-facing parameters without hand-editing JSON.

1. Define `PromptParams` (prompt text, negative, seed, width/height, frame count / fps if video).
2. Implement `WorkflowPatch` for each template (`image`, `video`).
3. `JobQueue` with concurrency policy (start with **1** in-flight GPU job).
4. Optional: WebSocket progress for ETA in UI.
5. Optional: `PromptManager` integration (Kimi K2.6) with safe fallback to raw prompt.

**Exit criteria**: Swap prompts/seeds from CLI or GUI without touching template files. If prompt manager is enabled, enhanced prompts are applied with timeout and fallback behavior.

---

## Phase 5 — Hardening and UX

**Objective**: Ready for daily driving.

1. Retries for transient network failures; strict timeouts.
2. Disk full handling; unique output names; optional manifest per run.
3. Packaging: document Matrix path, template path, and environment variables.
4. Optional: simple update check for templates vs ComfyUI node versions.

**Exit criteria**: You can run overnight batches with predictable failure behavior and logs.

---

## Suggested milestone ordering

| Milestone | Delivers |
|-----------|----------|
| M0 | Phase 1 complete |
| M1 | Phase 2 + ping |
| M2 | Phase 3 image only |
| M3 | Phase 3 video + larger downloads |
| M4 | Phase 4 patching + queue |
| M5 | Phase 5 polish |

Adjust if you add a GUI earlier—keep HTTP core merged first so UI work does not block backend correctness.
