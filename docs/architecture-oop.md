# Architecture: Object-Oriented Structure

This document describes a lean C++ host application that drives **Stability Matrix → ComfyUI** over its HTTP/WebSocket API. Inference stays in ComfyUI; C++ owns orchestration, configuration, and persistence.

An optional **prompt manager** layer can call an LLM endpoint (for example Kimi K2.6) to expand/refine prompts before workflow submission.

## Design goals

- **Thin domain layer**: no duplicate “graph engine” in C++—workflows remain JSON loaded from disk or embedded templates.
- **Testable seams**: networking and filesystem behind interfaces so you can mock ComfyUI in unit tests.
- **Explicit lifecycle**: one long-lived backend process (started externally by Matrix or optionally supervised by the app).

## Package diagram (logical)

```mermaid
flowchart TB
  subgraph app [Application]
    App[Application / CompositionRoot]
    CLI[CliController or MainWindow]
  end
  subgraph core [Core]
    Config[ConfigService]
    Workflow[WorkflowRepository]
    Jobs[JobQueue]
    Client[ComfyClient]
    Prompt[PromptManager]
    Download[ArtifactStore]
  end
  subgraph domain [Domain]
    Types[Types: JobId PromptParams ArtifactRef]
    Events[Events / Callbacks optional]
  end
  App --> CLI
  CLI --> Jobs
  CLI --> Prompt
  Prompt --> Jobs
  Jobs --> Client
  Jobs --> Workflow
  Jobs --> Download
  Client --> Config
  Workflow --> Config
```

## Class responsibilities

### Composition and entry

| Type | Responsibility |
|------|----------------|
| `Application` | Owns the process-wide context: loads config, constructs services, wires controllers, handles shutdown order. |
| `IController` / `CliRunner` (or `GuiMain`) | Binds user actions to use cases (submit job, cancel, list outputs). |

### Configuration

| Type | Responsibility |
|------|----------------|
| `AppConfig` | Plain data: Comfy base URL, timeouts, paths to workflow templates, default output directory, optional API key if you add auth later. |
| `ConfigService` | Load/merge from file + environment; validate URLs and paths; emit clear errors for missing fields. |

### Workflows

| Type | Responsibility |
|------|----------------|
| `WorkflowRepository` | Load API-format workflow JSON from disk; optional registry by name (`image_z_image_turbo`, `video_wan2_2_t2v`). |
| `WorkflowPatch` | Pure functions or small class: apply prompt, seed, dimensions, checkpoint overrides to a JSON template without re-serializing entire graphs by hand in scattered code. |

### Prompt management (optional)

| Type | Responsibility |
|------|----------------|
| `IPromptProvider` | Interface for prompt enhancement providers; enables fallback and unit tests without network calls. |
| `KimiPromptProvider` | Calls Kimi K2.6-compatible endpoint to rewrite/expand user prompt according to rules you define. |
| `PromptManager` | Decides whether to use raw prompt or enhanced prompt; applies timeout, fallback-to-raw behavior, and logging of prompt transforms. |

### ComfyUI integration

| Type | Responsibility |
|------|----------------|
| `IHttpClient` | Minimal abstraction over GET/POST (libcurl or other). |
| `ComfyClient` | Implements ComfyUI-specific calls: queue prompt, get history, fetch binary from `/view`, optional WebSocket subscription for progress. |
| `ComfyEndpoints` | Centralizes path strings (`/prompt`, `/history`, `/view`, `/object_info` if used). |

### Jobs and artifacts

| Type | Responsibility |
|------|----------------|
| `Job` | Value object: id, type (image/video), submitted payload snapshot, state. |
| `JobQueue` | Serial or limited concurrency for VRAM safety; maps `prompt_id` to `Job`; handles retries policy (optional). |
| `ArtifactStore` | Writes outputs to dated folders; stable naming; optional checksum sidecar. |

### Observability (optional but useful)

| Type | Responsibility |
|------|----------------|
| `ILogger` | Info/warn/error with correlation id per job. |
| `Metrics` (optional) | Count successes/failures, queue wait time. |

## Threading model (recommended)

- **UI thread** (if GUI): never block on HTTP; post work to a **job executor** thread pool with **concurrency = 1** for GPU-bound submissions unless you explicitly support multi-GPU or staggered pipelines.
- **Network I/O**: either blocking libcurl on worker threads or async client—pick one style and keep `ComfyClient` consistent.
- **Prompt enhancement call**: keep LLM call off UI thread; hard-timeout and fallback to original prompt to avoid blocking generation.

## Extension points

- **New models**: add workflow template + patch keys; no change to transport if node graph stays compatible.
- **TeaCache**: represented inside the workflow JSON; C++ only ensures the correct template is deployed with the ComfyUI instance that has TeaCache installed.
- **New prompt providers**: add another `IPromptProvider` implementation (local or cloud) without changing `JobQueue` or `ComfyClient`.

## Non-goals (keep out of v1)

- Reimplementing schedulers, VAE decode, or model loading in C++.
- Embedding Python inside the C++ binary unless you have a hard requirement—operational complexity usually exceeds benefit.
