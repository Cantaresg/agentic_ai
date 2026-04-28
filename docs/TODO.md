# TODO

Checklist derived from the implementation plan. Reorder as needed; keep **Phase 1** aligned with `implementation-plan.md`.

## Phase 1 — Setup (Stability Matrix + ComfyUI)

- [x] Install Stability Matrix on the target machine
- [x] Install/configure ComfyUI through Matrix; confirm launch
- [x] Install ComfyUI Manager; verify it loads without errors
- [x] Attempt ComfyUI-TeaCache integration; mark as optional/deferred due to compatibility
- [x] Download working image model and generate at least one image
- [x] Download working Wan T2V model stack and generate at least one video
- [x] Export **API-format** JSON templates into `workflows/` (`t2i_base.json`, `i2i_base.json`, `ti2v_base.json`)
- [ ] Record baseline timings and VRAM usage for reference resolutions
- [ ] Optional: Create Kimi K2.6 API credentials and verify endpoint connectivity

## Phase 1.5 — Baseline freeze (before Phase 2)

- [x] Save and version known-good **image** workflow JSON (`t2i_base.json`)
- [x] Save and version known-good **image-to-image** workflow JSON (`i2i_base.json`)
- [x] Save and version known-good **text+image-to-video** workflow JSON (`ti2v_base.json`)
- [x] Lock a safe preset profile (resolution/frames/steps/cfg/seed policy) in docs
- [x] Document TeaCache incompatibility and current workaround (disabled)

## Phase 2 — C++ skeleton

- [x] Create CMake project; Debug/Release configurations on Windows
- [ ] Add dependencies (HTTP + JSON + logging) - WinHTTP added; robust JSON/logging libs pending
- [x] Implement `AppConfig` + file load (current lightweight JSON parsing)
- [x] Implement `WorkflowRepository` (load templates from disk)
- [x] Add `--ping` (or similar) CLI command hitting ComfyUI
- [x] Add prompt manager config parsing (`prompt_manager` block)
- [x] Add `--enhance` CLI smoke command with fallback behavior
- [x] Add `--prepare` CLI command to patch a workflow template into a runnable payload JSON

## Phase 3 — ComfyClient

- [x] Implement `POST /prompt` submission (including UI workflow JSON -> API prompt-map normalization)
- [x] Implement completion detection via history API (`--wait --prompt-id`)
- [x] Implement artifact download to `ArtifactStore` output path (`--download --prompt-id`)
- [ ] Typed errors + structured logs per `prompt_id`

## Phase 4 — Patching and queue

- [x] Define `PromptParams` and patching for image template
- [x] Define patching for video template (length, fps, etc.)
- [x] `JobQueue` with safe concurrency (currently single in-flight mutex policy)
- [ ] Optional: WebSocket progress integration
- [ ] Optional: Implement `IPromptProvider` + `KimiPromptProvider` with timeout/fallback

## Phase 5 — Hardening

- [ ] Retry policy for transient HTTP failures
- [ ] Disk space checks or graceful failure on write errors
- [ ] User-facing docs: paths, ports, how to start Matrix/ComfyUI
- [ ] Version pin table: ComfyUI, Matrix, TeaCache, Wan nodes

## Documentation

- [ ] Keep `BUGS.md` updated as issues are found
- [x] Add `docs/overview.md` (entry point + links to other docs)
- [x] Add `config/app_config.example.json` (copy to `config/app_config.json`); repo `.gitignore` ignores the local copy
