# Project overview

**Purpose:** A small **C++ application** that talks to **ComfyUI** (usually launched via **Stability Matrix**) over its **HTTP API**. The heavy work—models, CUDA, TeaCache nodes, graphs—stays inside ComfyUI. The C++ side queues jobs, patches prompts into saved **API-format workflow JSON**, downloads finished images or videos, and handles logging and errors.

**Optional manager layer:** A prompt manager can call **Kimi K2.6** (or another provider) to refine prompts before they are sent to ComfyUI. This does not replace ComfyUI Manager; it is an app-level feature.

**Models in scope (per plan):**

- Image: **Z-Image-Turbo** (`Alibaba-PAI/Z-Image-Turbo` on Hugging Face)
- Video: **Wan2.2-T2V-1.3B** (`Wan-AI/Wan2.2-T2V-1.3B`) with **ComfyUI-TeaCache** in the graph for practical runs on **~8 GB VRAM** (e.g. RTX 4060 laptop)

**Current state:** Phase 1 baseline is complete (T2I, I2I, and TI2V workflows exported and verified in ComfyUI). C++ app implementation has not started yet.

**Known limitation:** TeaCache is currently disabled due to compatibility/import errors on the latest stack; baseline workflows run without TeaCache.

---

## Where to look when something breaks

| Situation | Open this |
|-----------|-------------|
| “What is this project supposed to be?” | This file (`overview.md`) |
| “What order do I install or build things?” | [`implementation-plan.md`](implementation-plan.md) — **Phase 1** is stack setup |
| “What classes or modules were we aiming for?” | [`architecture-oop.md`](architecture-oop.md) |
| “What usually goes wrong on Windows / VRAM / APIs?” | [`risks-and-gotchas.md`](risks-and-gotchas.md) |
| “What is the next concrete task?” | [`TODO.md`](TODO.md) |
| “Something failed; what did we observe?” | [`BUGS.md`](BUGS.md) |

---

## Configuration

1. Copy [`config/app_config.example.json`](../config/app_config.example.json) to **`config/app_config.json`** (same folder).
2. Edit URLs and paths for **your** machine. The example uses relative folders `workflows/` and `outputs/` next to the app; you can switch to absolute paths if you prefer.
3. If you use Git and the file may contain secrets or personal paths later, add `config/app_config.json` to `.gitignore` and keep only the **example** file in version control.

The example file lists the **keys** the C++ app is expected to read once implemented; if the program adds new settings, update the example in the same commit so “template vs reality” does not drift.

---

## Typical run (target end state)

1. Start **Stability Matrix** and launch **ComfyUI** (note the port in the Matrix UI—often `8188`).
2. Ensure `comfy.base_url` in `config/app_config.json` matches that host and port.
3. Run your C++ client (CLI or GUI): it loads a workflow template from `workflow_templates_dir`, patches prompt/seed/etc., `POST /prompt`, polls history, saves files under `output_dir`.

Until the client exists, use the **ComfyUI web UI** to validate graphs, then **export API-format JSON** into your `workflows/` folder as the canonical templates.

Current canonical templates:

- `workflows/t2i_base.json`
- `workflows/i2i_base.json`
- `workflows/ti2v_base.json`

---

## Repository layout (informal)

| Path | Role |
|------|------|
| `docs/` | Design notes, plan, risks, TODO, bugs, this overview |
| `config/app_config.example.json` | Safe template for local `app_config.json` |
| `workflows/` | *(You may create it.)* Exported ComfyUI API workflow JSON |
| `outputs/` | *(You may create it.)* Generated images and videos |

These folders are conventions for the upcoming C++ app, not hard requirements for ComfyUI itself.
