---
name: documentary studio app
overview: "Build a full-vision generative film studio app, optimized for documentary production but generic across production types (Documentary, Narrative Film, Music Video, Tutorial): a seven-agent Gemini pipeline (Researcher, Narrator/Writer, Critic, Director, Visual Director, Continuity with text+multimodal modes, VFX Supervisor with multimodal post-render QA), a pluggable Workflow Engine (t2i / i2i / ti2v / flf2v / storyboard / turnaround) with Local + RunPod ComfyUI execution targets and swappable image/video models, a low-fidelity storyboard pre-render gate, character turnaround sheet generation (IPAdapter FaceID + Wonder3D), TTS-driven timing layer (heuristic in Phase 2, real-TTS in Phase 3), AI music score, auto-assembly + EDL export, character LoRA training, citation-backed research dossier as fact-check ground truth, and project-level asset management. Initial target: 4 ten-minute Pro 1080p documentaries per month."
todos:
  - id: phase1-foundation
    content: "Phase 1 (wks 1-4): FastAPI + SQLModel scaffold, ProjectBrief + ReferenceDoc + ResearchDossier schemas, production-type presets (Documentary / Narrative Film / Music Video / Tutorial), reference doc ingestion (PDF/MD/URL), Gemini client with Pydantic schemas + Google Search grounding, Researcher+Narrator+Critic+Director Gems with caching, Research Discussion + Outline Discussion chat UIs, Critic→Researcher feedback loop for uncited claims, Next.js shell with dossier viewer + script diff viewer with citation tooltips, secrets in OS keyring"
    status: pending
  - id: phase2-engine
    content: "Phase 2 (wks 5-10): Workflow Engine (t2i/i2i/ti2v/flf2v/storyboard), Model Registry with sha256 pinning, ExecutionTarget ABC + LocalComfyTarget (configurable base_url + Test Connection) + RunPodComfyTarget (cold-start UX), target router, HeuristicTimingPlanner, RQ queue with idempotency keys, Visual Director (two-tier prompts, dossier-grounded) + Continuity (text + multimodal modes) + storyboard pass + Storyboard Sheet UI + basic VFX Supervisor (multimodal post-render QA with dossier era context, auto-regen max 2x), shot grid with storyboard side-by-side, side-channel runner, Workflow library and Models pages, full failure handling policy with auto-RunPod-shutdown"
    status: pending
  - id: phase3-audio
    content: "Phase 3 (wks 11-14): TTSProvider + MusicProvider interfaces, ElevenLabs + F5-TTS adapters, Stable Audio Open music adapter, TTSTimingPlanner (swap behind same ABC as P2 heuristic), Director-issued MusicCue spec, ffmpeg stitcher + audio mix with sidechain ducking, Resolve EDL exporter"
    status: pending
  - id: phase4-vfx-lora
    content: "Phase 4 (wks 15-19): Character Sheet Builder (turnaround workflow with IPAdapter FaceID/PuLID + optional Wonder3D, pre-populated by Researcher's CharacterProfile), Character ref library, LoRA training as a workflow kind on RunPod (training data sourced from approved sheet), project LoRA slots hot-loaded into t2i/ti2v/turnaround workflows, Master Character Sheet (multi-view, view-keyed) authoring UI, advanced VFX Supervisor (view-aware sheet comparison, dossier-grounded era checks, targeted prompt diffs, smarter auto-regen), side-channel UI polish (gallery, prompt history, drag-and-drop i2i)"
    status: pending
  - id: phase5-polish
    content: "Phase 5 (wks 20-23): Live cost meter with budget caps + auto-pause, resumability state machine across pod/app/laptop restarts, cost alerts and per-Gem/per-shot breakdowns, B2 archival"
    status: pending
  - id: kickoff-ready
    content: "All gaps patched: 7 agents (Researcher/Narrator/Critic/Director/Visual Director/Continuity/VFX Supervisor), citation-backed ResearchDossier as fact-check ground truth, generic production types, Research + Outline discussion modes, TimingPlanner ABC resolves chronological inversion, Local ComfyUI single-instance + Test Connection, formal Failure Handling Policy, storyboard pre-render gate, character turnaround sheets. Plan is ready for execution greenlight."
    status: pending
isProject: false
---

## Goals and non-goals

**Goals**
- End-to-end production of long-form generative video, with primary target: 10-minute Pro 1080p documentaries with 4-6 second shots, FLF character continuity, narration-driven shot timing, multimodal post-render QA, and explicit human approval gates.
- Generic enough to support other production types via project-type presets (Documentary, Narrative Film, Music Video, Tutorial) — same engine, swappable agent system prompts and asset schemas.
- 4 documentaries / month sustained throughput at the documentary baseline.
- Side-channel image and one-off video generation that share the same character/style assets.
- Live cost meter (Gemini + RunPod + TTS) with hard project budget caps.
- Resumable across pod restarts and laptop sleeps.
- User-controllable: swap image/video models per project, route per-job to local or RunPod, fork workflow templates, customize agent system prompts.

**Non-goals (v1)**
- Multi-user / collaborative editing.
- Cloud-hosted SaaS deployment.
- Mobile UI.
- Recurring props / vehicles / cross-episode motifs (each episode is locked to one historical period; no shared assets beyond per-episode character + location).
- Cross-episode character continuity (Galileo in episode 1, Newton in episode 2 — different LoRAs, different style anchors, no shared identity to maintain).
- Concurrent ComfyUI workloads on local target — app assumes exclusive use of the local ComfyUI instance while running.

## Recommended stack

- **Backend**: Python 3.12 + FastAPI + Pydantic v2 + SQLModel + RQ (Redis Queue).
- **Frontend**: Next.js 15 (App Router) + Tailwind + shadcn/ui + TanStack Query + WebSocket client.
- **DB**: SQLite (single-user); cache table for Gem outputs keyed by input hash.
- **Agent layer**: Raw `google-genai` SDK + Pydantic output schemas, no LangGraph/CrewAI.
- **GPU execution targets** (pluggable `ExecutionTarget` interface):
  - **`RunPodComfyTarget`**: persistent pod (A100 80GB Community) running ComfyUI on a network volume; app talks to ComfyUI HTTP API + WebSocket. Auto-shutdown after N min idle via RunPod GraphQL. Used for documentary-grade renders.
  - **`LocalComfyTarget`**: user's own ComfyUI on RTX 4060 8GB (already in their `agentic_ai` Stability Matrix setup). Used for fast previews and side-channel one-offs.
  - Routing: each workflow has `target_preference: "auto" | "local" | "runpod"`. "auto" picks based on model VRAM requirement vs local capacity, and per-project policy (e.g. "previews local, production runpod"). User can override per job.
- **Workflow Engine**: see dedicated section below. First-class `t2i`, `i2i`, `ti2v` (and internal `flf2v` for documentary FLF chains). All pluggable via the model registry.
- **Default ship-list of models** (curated; user can add more via the model registry — paths and download URLs are metadata, not hardcoded in workflows):
  - Image (t2i / i2i): FLUX.1 dev (primary), FLUX.1 schnell (fast preview), SDXL base+refiner (legacy fallback). User can drop in SD 3.5, FLUX variants, etc.
  - Video (ti2v / flf2v): Wan 2.2 14B FP8 (primary), Wan 2.2 5B (lighter), LTX-Video 2B (fast/local-friendly), Hunyuan Video 1.5 (alternative). User can add CogVideoX, future Wan releases, etc.
  - Auxiliary: IPAdapter (image conditioning) + IPAdapter FaceID / PuLID (identity lock for turnarounds), Wonder3D / Zero123++ (multi-view diffusion for character turnaround sheets), per-character LoRAs (project-trained), RealESRGAN-Video upscaler, RIFE interpolator.
- **TTS**: pluggable `TTSProvider` interface so the voice decision is deferred. Phase 3 ships with at least one cloud provider (ElevenLabs adapter) and one local provider (F5-TTS on pod adapter); user picks per-project at runtime. No code path assumes a specific provider.
- **BGM**: pluggable `MusicProvider` interface, mirrors TTS. Phase 3 ships with Stable Audio Open on the same pod as the video models (free, instrumental-score-friendly). Suno API and ElevenLabs Music adapters are interface implementations users can add later. Music is generated **per act** based on Director-issued `MusicCue` specs, not per shot.
- **Storage**: Local project folder + Backblaze B2 for archived projects.
- **Optional later**: Tauri desktop shell over the Next.js frontend so it ships as one app.

## Production types and the Project Brief

The pipeline is parameterized by **production type**. v1 ships with four presets, each defining: agent system prompts, expected brief schema, default style anchors, and default workflow choices.

```python
ProductionType = Literal["documentary", "narrative_film", "music_video", "tutorial"]

class ProjectBrief(BaseModel):
    project_id: str
    type: ProductionType
    title: str
    logline: str
    design_pillars: list[str]            # e.g. "Reasonable Errors", "human heartbeat"
    narrative_objectives: list[str]
    target_runtime_s: int
    historical_period: str | None        # documentary-specific; None for fiction
    references: list[ReferenceDoc]       # PDFs, MD, URLs, in-app uploads
    style_anchors: StyleAnchors          # episode/project-wide visual style
    custom_system_prompts: dict[str, str] | None  # override per-agent prompts

class ReferenceDoc(BaseModel):
    id: str
    name: str
    source: Literal["upload", "url", "in_repo_docs"]
    path_or_url: str
    format: Literal["markdown", "pdf", "txt", "html", "image"]
    summary: str | None                  # auto-generated for fast Critic grounding
```

References can come from anywhere: the user's `/docs` folder, file uploads through the UI, or web URLs. PDFs are extracted to text on ingestion; markdown is passed through; images are stored as visual references. The full corpus is loaded into the Gemini context for Narrator and Critic (Gemini 2.5 Pro's 1-2M token window means RAG isn't needed at v1).

The `custom_system_prompts` field lets advanced users override any agent's behavior per-project without forking the codebase.

## User journey (project creation to first finished episode)

```
1. Create Project
   - Pick production type (preset selects agent prompts + workflow defaults)
   - Title, logline, design pillars, narrative objectives
   - Configure execution targets (test local ComfyUI connection, RunPod credentials)
   - Pick image and video models (defaults from preset; user can override)
   - Set budget caps (project, episode, daily)

2. Create Episode
   - Title, logline, target runtime, historical period (if applicable)
   - Upload reference docs (drag-drop PDFs/MD or paste URLs or pick from /docs)
   - Set style anchors (or accept project defaults)

3. Research Discussion + Curation
   - **Discuss**: chat-with-Researcher UI; user iterates on era scope, key figures, contested vs settled history, "Reasonable Errors" angle. Researcher uses Gemini Google Search grounding + uploaded refs; user can paste additional references mid-chat
   - **Propose**: when user requests, Researcher emits a draft `ResearchDossier` (citations, timeline, character profiles, era context, reasonable errors, open questions) — every item starts as `unverified`
   - **Curate**: Dossier Curation view; user walks each item and marks ✓ verified / ✗ rejected / ✎ user-edited / ⟳ needs more research. User can add their own `UserAssertion` claims with or without citations. User clicks source links to verify against original sources.
   - **Lock**: when user clicks "Lock Research", `locked_at` and `user_signoff=true` are stamped, rejected items are filtered out for downstream agents, version increments
   - User can re-open and re-iterate any time, producing a new locked version

4. Build Master Character Sheet (one-time per character)
   - For each recurring historical figure (often pre-populated by Researcher's `CharacterProfile`): upload 1-3 reference images + accept/edit Researcher's `period_appearance` description + era constraints
   - Run `turnaround` workflow (IPAdapter FaceID + optional Wonder3D) to generate a multi-view character sheet
   - User approves the sheet → it populates Master Character Sheet, IPAdapter ref pool, and LoRA training dataset

5. Outline Discussion
   - Chat-with-Narrator UI: user iterates with the Narrator Gem to refine the outline; Narrator has full dossier in context and can pull specific events/characters from it
   - When user clicks "Lock Outline", the agreed outline is committed and Narrator drafts v1 of the script

6. Script Review Loop
   - Critic + Director run in parallel on each draft. Critic uses dossier as ground truth.
   - If Critic blocks on missing dossier coverage, the loop bounces back to the Researcher to expand the dossier on that specific topic before next revision
   - User sees flagged issues per beat with severity + the dossier citations backing them
   - Auto-revise up to 3 rounds; surfaces to user gate after that
   - User clicks "Approve Script" to proceed

7. Timing & Shot Planning
   - HeuristicTimingPlanner (Phase 2) or TTSTimingPlanner (Phase 3) produces per-beat duration budget
   - Visual Director generates ShotList with per-shot two-tier prompts (storyboard + final), durations, character refs, framing/angle, era-grounded by dossier
   - Continuity Gem reviews ShotList holistically (text-level, pre-storyboard)
   - User clicks "Approve Shot List" to proceed to storyboard

8. Storyboard Pass (cheap pre-render gate, ~$2 / 30-45 min for a 10-min episode)
   - Workflow engine runs `storyboard` jobs at low fidelity for every shot
   - Continuity Gem reviews the assembled storyboard sheet multimodally (eyeline, 180° rule, scale, comp rhythm)
   - User reviews the storyboard grid; can edit individual prompts and re-run specific panels
   - User clicks "Approve Storyboard" to commit to full-fidelity render

9. Full-fidelity Render & QA
   - Per-shot keyframe (FLUX dev) + clip (Wan 2.2 FLF or LTX) generation
   - VFX Supervisor reviews each rendered shot multimodally, comparing against Master Character Sheet, the corresponding storyboard panel, AND dossier era context (technology, light sources, period costume)
   - User reviews each shot in the grid: approve / regen / skip / send to local for fast iteration

10. Audio
    - TTS render via configured provider
    - MusicProvider renders per-act score from Director's MusicCues
    - Auto-mix narration + music + SFX with sidechain ducking

11. Export
    - Auto-stitched MP4 + DaVinci Resolve EDL/XML for manual polish
    - Storyboard PDF + ResearchDossier PDF (with citations) as project artifacts
```

## Workflow Engine

The documentary pipeline is built **on top of** a generic workflow engine, not the other way around. The same engine powers both the orchestrated documentary renders and the standalone "side-channel" workflows the user can run directly.

### Workflow kinds (v1)

- **`t2i`** (text-to-image): prompt + negatives + cfg + steps + sampler + seed -> image
- **`i2i`** (image-to-image): input image + prompt + denoise strength -> image
- **`ti2v`** (text+image-to-video): input image + motion prompt + frames + fps -> video clip
- **`flf2v`** (first-last-frame-to-video, used internally by the documentary pipeline): start image + end image + motion prompt -> video clip with continuity
- **`storyboard`** (low-fidelity composition pre-render, internal): cheap schematic render of every shot at FLUX-schnell quality before full-fidelity rendering — feeds Continuity multimodal review and human pre-render approval. Same engine as `t2i`, just bound to a fast model + schematic style prefix.
- **`turnaround`** (multi-view character sheet): single reference image + character description -> multi-view sheet (front / 3/4 / side / back / expressions). v1 implementation: IPAdapter FaceID / PuLID for identity lock, optionally chained with Wonder3D / Zero123++ for true view-consistent rotation. Outputs a structured sheet that feeds the Master Character Sheet, IPAdapter conditioning during shot generation, and LoRA training data.

Each kind has a **base ComfyUI workflow JSON template** in `comfy_workflows/<kind>/<model_id>.json`. User can fork base templates into their own custom workflows under `<project>/workflows/` or `<user>/workflows/`. The app provides a typed parameter UI on top; the JSON is the source of truth.

### Model registry

```python
class ModelFile(BaseModel):
    role: Literal["unet", "vae", "text_encoder", "clip", "lora", "controlnet", "ipadapter"]
    download_url: str
    sha256: str
    target_path: str         # relative path under ComfyUI/models/

class ModelDef(BaseModel):
    id: str                  # "flux1-dev", "wan22-14b-fp8", "ltx-video-2b"
    name: str
    family: Literal["flux", "sdxl", "sd3", "wan", "hunyuan", "ltx", "cogvideo"]
    kinds: list[Literal["t2i", "i2i", "ti2v", "flf2v"]]
    vram_min_gb: int
    license: str
    files: list[ModelFile]
    params_schema: type[BaseModel]   # what params this model accepts (cfg range, samplers, max frames, etc.)
    workflow_template: str            # path to ComfyUI JSON template
```

App ships with a curated registry. User can install additional models via a "Models" page in the UI: paste a Civitai/HuggingFace URL or upload a manifest, and the app downloads to the chosen execution target's storage and registers it.

### Execution target abstraction

```python
class ExecutionTarget(ABC):
    name: str                # "local-rtx4060", "runpod-a100-80g"
    vram_gb: int
    @abstractmethod
    async def submit(self, workflow_json: dict) -> JobHandle: ...
    @abstractmethod
    async def status(self, handle: JobHandle) -> JobStatus: ...
    @abstractmethod
    async def fetch_outputs(self, handle: JobHandle) -> list[Path]: ...
    @abstractmethod
    async def install_model(self, model: ModelDef) -> None: ...

class LocalComfyTarget(ExecutionTarget): ...    # talks to localhost:8188
class RunPodComfyTarget(ExecutionTarget): ...   # talks to pod's ComfyUI HTTP API, plus pod lifecycle
```

### Routing logic

For every job submission, the engine resolves a target via this priority:

1. Explicit per-job override from the UI (user clicked "run on RunPod").
2. Workflow's `target_preference` field (set when user saves a workflow): `"auto" | "local" | "runpod"`.
3. Project-level default (e.g. "previews local, production runpod").
4. App default: `"auto"`.

`"auto"` resolves by: if `model.vram_min_gb <= local.vram_gb` and the workflow is marked as a "preview-class" workflow (low resolution, low frames), prefer local. Otherwise route to RunPod.

### Documentary pipeline composition

The Visual Director's `ShotList` translates to workflow jobs in two passes:

**Pass 1 — Storyboard (low-fidelity pre-render gate):**
- For every shot, one `storyboard` workflow run (FLUX schnell, ~768x432, schematic style prefix, ~$0.01-0.02/shot, ~30s render time) using `Shot.storyboard_prompt`.
- Continuity Gem reviews the assembled storyboard panels multimodally (catches eyeline mismatch, 180° rule breaks, scale problems, hand-in-frame issues).
- Human gate: user reviews the full storyboard sheet, can revise individual shot prompts, then approves to proceed.
- For a 120-shot episode: ~$1.50-2.50 total cost, ~30-45 min wall-clock — saves $10-30 in avoided full-render rework.

**Pass 2 — Full-fidelity render:**
- For each `Shot` with `requires_flf=true`: 2x `t2i` jobs (start + end keyframes, with character LoRAs + IPAdapter applied) followed by 1x `flf2v` job.
- For each `Shot` with `requires_flf=false`: 1x `t2i` job followed by 1x `ti2v` job.
- VFX Supervisor reviews each rendered shot multimodally; comparison against the corresponding storyboard panel sharpens the "feels wrong" check.
- Documentary jobs default to `target_preference="runpod"` for quality. User can flip individual shots to local for preview.

**Optional Pass 0 — Character turnarounds (one-time per character per project):**
- `turnaround` workflow run per character to produce the multi-view sheet, populating the Master Character Sheet, IPAdapter ref pool, and LoRA training dataset. Reused across every episode in the project.

### What the user gets in the UI

- **Workflow library**: browse/edit/save t2i, i2i, ti2v workflow templates per model.
- **Models page**: see installed models per target, install/remove, see VRAM requirements vs target capacity.
- **Standalone workflow runs**: run any workflow directly with arbitrary parameters; outputs appear in a project's "Side-channel" gallery.
- **Per-job target override**: a "run on..." dropdown on every workflow run.
- **Documentary pipeline** uses the same engine under the hood; nothing is duplicated.

## High-level architecture

```mermaid
flowchart TD
    Brief[Project Brief + Reference Docs<br/>type: documentary or other] --> Research[Research Discussion<br/>chat with Researcher Gem<br/>+ Google Search grounding]
    Research --> Dossier[(Locked ResearchDossier<br/>citations, timeline, era context,<br/>characters, reasonable errors)]
    Dossier --> Outline[Outline Discussion<br/>chat with Narrator]
    Outline --> Narrator[Narrator Gem<br/>grounded in Dossier]
    Narrator --> ScriptV[Script vN]
    ScriptV --> Critic[Critic Gem<br/>Dossier as ground truth]
    ScriptV --> Director[Director Gem]
    Dossier --> Critic
    Dossier --> Director
    Critic --> Loop{Issues?}
    Director --> Loop
    Loop -->|missing coverage| Research
    Loop -->|yes, max 3 rounds| Narrator
    Loop -->|approved| HumanGate1[Human Gate 1: Script]
    HumanGate1 --> TimingPlanner[TimingPlanner<br/>heuristic P2 / TTS P3]
    TimingPlanner --> VisualDir[Visual Director Gem<br/>two-tier: storyboard + final prompts<br/>era-grounded by Dossier]
    Dossier --> VisualDir
    VisualDir --> ContinuityText[Continuity Gem<br/>text-level pre-storyboard]
    ContinuityText --> HumanGate2a[Human Gate 2a: Shot List]
    HumanGate2a --> StoryboardPass[Pass 1: Storyboard<br/>FLUX schnell, ~$2/episode]
    StoryboardPass --> ContinuityVisual[Continuity Gem<br/>multimodal storyboard review]
    ContinuityVisual --> HumanGate2b[Human Gate 2b: Storyboard Sheet]
    HumanGate2b --> WorkflowEngine
    Turnaround[Optional Pass 0:<br/>Character Turnarounds<br/>IPAdapter+Wonder3D] --> MasterSheet[Master Character Sheet]
    MasterSheet --> WorkflowEngine
    SideChannel[Side-channel Runs<br/>t2i, i2i, ti2v, turnaround] --> WorkflowEngine
    WorkflowEngine[Workflow Engine<br/>+ Model Registry<br/>+ Router] --> Local
    WorkflowEngine --> RunPod
    Local[Local ComfyUI<br/>RTX 4060 8GB] --> Outputs
    RunPod[RunPod ComfyUI<br/>A100 80GB] --> Outputs
    Outputs[Pass 2: Final Keyframes + Clips] --> VFX[VFX Supervisor Gem<br/>multimodal post-render QA<br/>vs Master Sheet + Storyboard + Dossier era]
    Dossier --> VFX
    VFX -->|approve| ShotReview[Human Gate 3: Per-shot Review]
    VFX -->|regen, max 2| WorkflowEngine
    VFX -->|manual_review| ShotReview
    ShotReview --> Assembler[Auto Assembler]
    TTSGen[TTSProvider<br/>ElevenLabs / F5-TTS] --> AudioMix
    MusicGen[MusicProvider<br/>Stable Audio Open] --> AudioMix
    Assembler --> AudioMix
    AudioMix --> FinalCut[Final MP4 + Resolve EDL]
```

## Agent contracts (Pydantic schemas + system prompts)

Every Gem call is structured: strict Pydantic output schema, system prompt stored as a tunable markdown file under `prompts/`, validation failure triggers a repair-retry (max 3) with the schema and the validation error fed back to the model. Three failures escalate to the human approval queue.

### Shared types

```python
from typing import Literal
from pydantic import BaseModel

Severity = Literal["block", "warn", "fyi"]
Assessment = Literal["approve", "revise", "reject"]
VerificationStatus = Literal[
    "unverified",       # Researcher proposed it, user hasn't reviewed
    "verified",         # user explicitly accepted as accurate
    "rejected",         # user rejected; excluded from downstream context
    "needs_more_research",  # user wants Researcher to dig deeper
    "user_edited"       # user modified the claim (counts as verified)
]
```

### 1. Researcher Gem (`prompts/researcher.system.md`) — historical research and citation grounding

The Researcher runs **first** in the pipeline. It builds the factual foundation that every downstream agent leans on. Without it, the Critic is just guessing what's anachronistic from training-data memory; with it, the Critic has citation-backed ground truth.

```python
class Citation(BaseModel):
    citation_id: str
    type: Literal["primary_source", "academic_paper", "popular_book", "encyclopedia", "user_provided", "web"]
    title: str
    author: str | None
    year: int | None
    url: str | None
    reliability: Literal["high", "medium", "low", "user_assertion"]
    relevant_quote: str | None

class HistoricalEvent(BaseModel):
    event_id: str
    date: str                        # ISO 8601 or "circa 1543"
    title: str
    description: str
    location: str | None
    primary_actors: list[str]
    significance: str                # why it matters for this episode
    citation_ids: list[str]
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None

class CharacterProfile(BaseModel):
    figure_id: str
    name: str
    birth_year: int | None
    death_year: int | None
    role: str                        # "astronomer", "patron", "rival"
    biography_summary: str
    key_works: list[str]
    relationships: list[str]
    period_appearance: str           # how they likely looked / dressed in period
    citation_ids: list[str]
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None

class EraContext(BaseModel):
    period_label: str                # "Late Renaissance Europe, 1543-1610"
    geographic_focus: list[str]
    technology_available: list[str]  # tools / instruments / transport / measurement
    social_context: str
    political_context: str
    religious_context: str
    everyday_life: str
    key_unknowns: list[str]          # contested by historians
    verification_status: VerificationStatus = "unverified"
    user_notes: str | None = None

class UserAssertion(BaseModel):
    """A claim the user added directly, bypassing Researcher proposal."""
    assertion_id: str
    claim: str                       # e.g. "Galileo's mother was named Giulia Ammannati"
    domain: Literal["era_context", "timeline", "character", "concept", "reasonable_error", "other"]
    user_provided_citation: Citation | None  # optional but recommended
    notes: str | None

class ResearchDossier(BaseModel):
    episode_id: str
    version: int
    discussion_summary: str          # what user explicitly directed in the chat
    era_context: EraContext
    timeline: list[HistoricalEvent]  # chronologically ordered
    characters: list[CharacterProfile]
    key_concepts: list[str]          # scientific concepts to be explained
    reasonable_errors: list[str]     # period-correct misconceptions ("Reasonable Errors")
    open_questions: list[str]        # unresolved items for the Writer
    citations: list[Citation]
    user_assertions: list[UserAssertion]  # user-added claims, treated as authoritative
    summary: str                     # narrative hook handed to the Writer
    locked_at: str | None            # ISO 8601 timestamp when user clicked "Lock Research"
    user_signoff: bool = False       # True only when user explicitly locked
```

**User curation contract**: the dossier is a Researcher proposal, not a Researcher decree. Before lock, every `HistoricalEvent`, `CharacterProfile`, and `EraContext` field starts at `unverified`. The user must walk the dossier and mark each item:
- ✓ `verified` — accept as-is
- ✗ `rejected` — exclude from all downstream agent context
- ✎ `user_edited` — user fixed the claim inline (counts as verified)
- ⟳ `needs_more_research` — bounces back to Researcher with the user's note

The user can also add `UserAssertion` items directly (their own claims, with or without their own citations). These are treated as authoritative in the project.

When the user clicks **Lock Research**, the orchestrator constructs the **active dossier view** for downstream agents by filtering out `rejected` items and surfacing `unverified` items as soft-warnings to the Critic (which will treat unverified claims more skeptically). The act of locking is recorded with `locked_at` and `user_signoff=true`.

System prompt (sketch):

> You are the Scientific Researcher for a documentary series. You build the factual foundation the Writer (Narrator) and Fact-Checker (Critic) depend on.
>
> INPUT: project brief, episode topic, user-provided reference docs, transcript of the discussion you just had with the user.
>
> OUTPUT: strict `ResearchDossier` JSON. Hand this to the Writer.
>
> RULES:
> - **Cite everything.** Every event, character claim, or technical statement must reference at least one `citation_id`.
> - Distinguish primary sources (period documents, contemporary letters, original scientific papers) from secondary (modern history books, encyclopedias, web).
> - Stay scoped to the era and geographic focus the user specified. Don't drift into adjacent eras.
> - Surface "Reasonable Errors" — period-correct misconceptions held by smart people of the time, given the tools they had. These are gold for Freeman-style narratives. Don't sneer at them; explain why they were reasonable given what was knowable.
> - Flag what is genuinely contested by historians vs settled fact in `key_unknowns` and `open_questions`.
> - Prioritize user-provided references in `ProjectBrief.references`. Treat them as authoritative within the project unless they directly contradict primary sources — in which case flag the conflict.
> - When using web search (Gemini grounded search), prefer .edu / .gov / .org / scholar.google.com / jstor.org / archive.org over commercial blog content.
> - Do NOT write narrative voiceover. That's the Writer's job. You build the factual foundation; they build the story.
> - When you're uncertain, say so explicitly. Better a flagged unknown than a confident hallucination.
>
> For non-documentary production types this role morphs via the production-type preset:
> - **Narrative Film**: World-building Researcher (real or fictional setting + lore + period accuracy)
> - **Music Video**: Concept Researcher (song meaning + visual themes + cultural context)
> - **Tutorial**: Subject Matter Expert (concepts + accurate explanations + common misconceptions)

**Research Discussion + Curation mode**: Phase 1 ships two integrated UIs:

1. **Research Discussion chat** (analogous to Outline Discussion): user chats with Researcher to scope the era, drill into specific events/figures, paste additional references mid-conversation, push back on framings.

2. **Dossier Curation view**: a structured editor of the proposed dossier with verification controls per claim:
   - Each `HistoricalEvent`, `CharacterProfile`, and `EraContext` field has ✓/✗/✎/⟳ buttons.
   - Inline citation cards expand to show source title, author, year, URL, and the relevant quote — clickable to open in a new tab for source verification.
   - An "Add Assertion" button lets the user contribute their own claims (with or without their own citation) — these become `UserAssertion` items and are treated as authoritative.
   - A `needs_more_research` action with a note field bounces the item back to the Researcher, who runs another grounded search with the user's hint.
   - A "Bulk Accept All from Citation X" shortcut for trusted sources.

The dossier cannot be locked until every item has been touched (or the user explicitly clicks "Accept All Remaining as Unverified" with a confirmation). On lock, `locked_at` and `user_signoff=true` are stamped, version increments, and downstream agents are unblocked.

User can re-open and re-iterate at any time, producing a new dossier version. Old versions are kept for audit; downstream agents always run against the most recent locked version.

**Tooling**: uses Gemini 2.5 Pro with Google Search grounding enabled. User-provided reference docs always take priority over web search results.

### 2. Narrator Gem (`prompts/narrator.system.md`)

```python
class ScriptBeat(BaseModel):
    beat_id: str
    section: Literal["cold_open", "act_1", "act_2", "act_3", "outro"]
    narration: str               # spoken text only, no stage directions
    emotional_tone: str          # "wonder" | "tension" | "revelation" | ...
    historical_period: str | None
    key_concepts: list[str]      # tags for the Critic to fact-check
    visual_intent: str           # rough hint to Visual Director (NOT a prompt)

class ScriptDraft(BaseModel):
    episode_id: str
    version: int
    title: str
    logline: str
    beats: list[ScriptBeat]
    estimated_runtime_s: int     # word_count / 150wpm * 60
    revision_notes: str | None
```

System prompt (sketch — full markdown lives in `prompts/narrator.system.md`):

> You are the Narrator for a Freeman-style historical-science documentary. Voice: calm, intimate, measured. Lean into "Reasonable Errors" — moments where the best science of the time was wrong for honest reasons. The human heartbeat of discovery.
>
> INPUT: project brief, episode brief, the locked `ResearchDossier` from the Researcher (your factual ground truth — every claim you make must be supported by it), the agreed outline from the Outline Discussion, prior draft + Critic + Director feedback (on revision rounds).
>
> Rules:
> - **Stay grounded in the dossier.** Do not invent dates, names, events, or scientific claims that aren't supported by `ResearchDossier`. If you need a fact the dossier doesn't have, leave a `[NEEDS_RESEARCH: ...]` marker for the Critic to surface.
> - Use `dossier.reasonable_errors` as story fuel — these are the heart of the Freeman tone.
> - Reference `dossier.open_questions` to know what historians genuinely debate; don't pretend it's settled.
> - `narration` fields contain ONLY spoken voice-over. No stage directions, no `[scene cut]`, no parentheticals (except the `[NEEDS_RESEARCH: ...]` marker above).
> - Beats are ~30–90 words each (≈12–35 s spoken at 150 wpm).
> - Total runtime target: 600 s ± 30 s.
> - Tag every period-sensitive claim in `key_concepts` so the Critic can verify against the dossier.
> - `visual_intent` is a hint, not a prompt. Do NOT specify camera or lighting — the Visual Director owns that.
> - On revisions, address every `block` issue from Critic and Director. Acknowledge `warn` issues in `revision_notes`.
>
> Return strict JSON matching the `ScriptDraft` schema. No prose preamble.

### 3. Critic Gem (`prompts/critic.system.md`)

```python
class FactCheckIssue(BaseModel):
    beat_id: str
    severity: Severity
    category: Literal["anachronism", "factual_error", "geographic", "attribution", "uncited_claim"]
    quoted_text: str             # verbatim from the script
    issue: str
    source_citation: str | None  # required for severity=="block"
    suggested_fix: str | None

class CriticReport(BaseModel):
    script_version: int
    issues: list[FactCheckIssue]
    overall_assessment: Assessment
    summary: str
```

System prompt (sketch):

> You are a skeptical historian of science peer-reviewing a documentary script.
>
> GROUNDING: The Researcher's locked `ResearchDossier` is your primary ground truth. The `UserAssertion` items and `verified` / `user_edited` claims are HIGHEST authority — never block on contradicting them; instead flag the contradiction as `fyi` for the user to resolve. The `unverified` claims are still usable but treat them more skeptically — prefer to flag derived script claims as `warn` rather than `block` when the dossier source is itself unverified. The `rejected` items are excluded from your context entirely. The user-provided `ProjectBrief.references` are also authoritative. Web search is a fallback, used only to verify dossier claims you suspect are wrong.
>
> Workflow per script beat:
> 1. For every period-sensitive claim, locate it in the dossier (`timeline`, `characters`, `era_context.technology_available`, `key_concepts`).
> 2. If the claim contradicts the dossier → `factual_error` or `anachronism`, severity `block`, cite the dossier `citation_id`.
> 3. If the claim isn't in the dossier and isn't obvious common knowledge → `uncited_claim`, severity `warn`. Do NOT block on missing dossier coverage; instead `suggested_fix` should be "ask Researcher to expand dossier on X".
> 4. If the claim contradicts a primary source the dossier itself acknowledges as contested (`era_context.key_unknowns`) → `fyi`, note that the dossier flags this as debated.
> 5. Flag any `[NEEDS_RESEARCH: ...]` markers from the Narrator with severity `block` and route them to the Researcher.
>
> Severity guide:
> - `block`: factually wrong against dossier or primary sources; must be revised. **Requires** a `citation_id` from the dossier OR a verbatim primary source quote. No citation ⇒ auto-downgrade to `warn`.
> - `warn`: plausible but uncited or simplified beyond accuracy.
> - `fyi`: stylistic / pedantic / contested-among-historians, non-blocking.
>
> Do NOT critique narrative or tone — that's the Director's job.

### 4. Director Gem (`prompts/director.system.md`)

```python
class DirectorNote(BaseModel):
    beat_id: str | None          # None = whole-script note
    pillar: Literal["emotional_arc", "design_pillar", "narrative_objective", "pacing", "tone"]
    severity: Severity
    issue: str
    suggested_fix: str | None

class MusicCue(BaseModel):
    cue_id: str
    section: Literal["cold_open", "act_1", "act_2", "act_3", "outro"]
    mood: str                    # "contemplative awe", "rising tension", "intimate sorrow"
    instrumentation: str         # "low strings, sparse piano, sub-bass drone"
    length_s: int                # matches section runtime
    intensity_curve: Literal["flat", "build", "swell_release", "decay", "two_peak"]
    reference_descriptor: str    # "Olafur Arnalds + Trent Reznor", style anchor for the music model
    duck_under_narration: bool   # default True; False for cold open / instrumental beats

class DirectorReport(BaseModel):
    script_version: int
    notes: list[DirectorNote]
    music_cues: list[MusicCue]   # one per section minimum
    overall_assessment: Assessment
    summary: str
```

System prompt (sketch):

> You are the Director, guarding the project's design pillars and narrative objectives defined in the brief and outline.
>
> Evaluate ALIGNMENT, not facts. The Critic owns facts. But the dossier is also yours — use `dossier.summary` and `dossier.reasonable_errors` to check whether the Narrator is hitting the human story the research surfaced.
>
> Check: does each beat advance the emotional arc? Are the design pillars present (e.g., "Reasonable Errors", "human heartbeat")? Did the Narrator actually use the "Reasonable Errors" the Researcher surfaced, or skip past them? Does the act structure match the outline? Pacing — cold open <60 s, no act >4 min, outro lands the theme. Tone consistency — no whiplash.
>
> ALSO produce a `music_cues` list — one cue per section minimum. Each cue defines mood, instrumentation, length, and an intensity curve. Cues should evolve cohesively across the episode (don't switch genres act-to-act). The Music Provider will use these to generate the score in Phase 3.
>
> If you spot a factual issue, leave it for the Critic.

Director and Critic run **in parallel**, not sequentially — the orchestrator fans out, then merges issues for the Narrator's revision pass.

### 5. Visual Director Gem (`prompts/visual_director.system.md`)

```python
class StyleAnchors(BaseModel):
    aesthetic: str               # "Werner Herzog meets Carl Sagan, painterly"
    color_palette: str           # "deep teal shadows, warm amber highlights"
    lighting: str                # "Bortle 1 starlit, low-key chiaroscuro"
    camera: str                  # "35mm anamorphic, slow dolly, shallow DOF"
    aspect_ratio: Literal["16:9", "2.39:1", "4:3"]
    fps: int

class Shot(BaseModel):
    shot_id: str
    beat_id: str                 # which Narrator beat this shot serves
    narration_text: str          # spoken text aligned to this shot
    duration_s: float            # locked by TTS timing planner
    storyboard_prompt: str       # schematic / compositional, framing-focused, used for Pass 1 storyboard
    image_prompt_start: str      # full-fidelity, used for Pass 2 final render
    image_prompt_end: str | None # None for static shots
    video_motion_prompt: str     # motion + camera move ONLY
    framing: Literal["ECU", "CU", "MCU", "MS", "MLS", "LS", "ELS", "OTS", "POV", "insert"]
    camera_angle: Literal["eye", "low", "high", "dutch", "birds_eye", "worms_eye"]
    character_ids: list[str]     # refs to project CharacterAssets
    location_id: str | None
    requires_flf: bool           # Wan 2.2 FLF vs T2V
    seed_strategy: Literal["fixed_per_character", "shot_specific", "random"]
    notes: str

class ShotList(BaseModel):
    episode_id: str
    script_version: int
    style_anchors: StyleAnchors  # episode-wide; inherited by every shot
    shots: list[Shot]
```

System prompt (sketch):

> You are the Visual Director / Prompt Engineer.
>
> Input: approved `ScriptDraft` + locked `ResearchDossier` + project `StyleAnchors` + TTS timing plan + character/location asset library.
>
> Use `dossier.era_context.technology_available` and `dossier.characters[].period_appearance` to ground every prompt in period-accurate visuals (correct clothing, props, light sources, architecture). Anachronistic prompts will be caught downstream by the VFX Supervisor — easier to get it right here.
>
> Rules:
> - Plan a sequence of DISTINCT shots, 4–8 s each. Documentaries cut. Cuts hide drift.
> - **Two-tier prompt output per shot:**
>   - `storyboard_prompt`: schematic, composition-first. Treat as a charcoal/marker storyboard panel — focus on framing, blocking, eyelines, character positions, dominant lines, mood. NO photoreal-only style cues. Example: *"Storyboard panel, charcoal sketch, monochrome. Wide shot, low angle. Galileo seated foreground left, telescope center frame, window casting light from upper right. Three students standing in a semicircle behind him. Diagonal composition, 1/3 sky, 2/3 floor."*
>   - `image_prompt_start` / `image_prompt_end` / `video_motion_prompt`: full-fidelity production prompts (your existing prompt-craft rules apply).
> - Both prompt tiers must encode the SAME composition. The storyboard pass is a check on your composition; if a shot looks wrong in storyboard, the full-fidelity render won't save it.
> - `framing` and `camera_angle` are explicit fields — fill them every time. They're consumed by the Continuity Gem when reviewing storyboards (catches "5 close-ups in a row" type mistakes).
> - For continuous action across cuts: `requires_flf=true` with both `image_prompt_start` and `image_prompt_end`.
> - For establishing/static shots: `image_prompt_end` may be null.
> - Reference characters by `character_ids` from the project library — do NOT re-describe them in the prompt. Names + LoRA + IPAdapter do the work.
> - Reference locations by `location_id` the same way.
> - `video_motion_prompt` describes ONLY motion + camera move. The subject is anchored by the start image.
> - Inherit `StyleAnchors` at the episode level; do not repeat them per-shot unless overriding.
> - `sum(duration_s) == sum(TTS-planned durations)` within ±0.2 s.
> - `seed_strategy="fixed_per_character"` for any recurring character.

### 6. Continuity Gem (`prompts/continuity.system.md`)

```python
class ContinuityIssue(BaseModel):
    shot_ids: list[str]          # the shots involved (usually adjacent)
    category: Literal["identity_drift", "location_drift", "lighting_jump", "geometry_jump", "repetition", "pacing"]
    severity: Severity
    issue: str
    suggested_fix: str | None

class ContinuityReport(BaseModel):
    shotlist_version: int
    issues: list[ContinuityIssue]
    overall_assessment: Literal["approve", "revise"]
    summary: str
```

System prompt (sketch):

> You are the Continuity Gem. You operate in TWO modes.
>
> **Text mode** (called once, after Visual Director outputs the ShotList, before any GPU compute):
> Walk the shots in order. Check:
> - Identity drift: a character's appearance changes between shots without story reason.
> - Location drift: same location described inconsistently.
> - Lighting jumps: golden-hour ⇒ night mid-scene with no transition beat.
> - Geometry jumps: subject on the left in shot N, right in shot N+1, no camera move to justify.
> - Repetition: same shot type 3+ in a row (use the explicit `framing` field).
> - Pacing: 5+ short shots (<3 s) or 3+ long shots (>8 s) in a row.
>
> **Multimodal mode** (called once, after the storyboard pass, before full-fidelity render):
> You receive the storyboard panels alongside the ShotList. Review the visual composition:
> - Eyeline mismatches between adjacent shots.
> - 180° rule violations (camera crossing the line of action without justification).
> - Scale/proportion inconsistencies (character looks tall in shot N, short in shot N+1).
> - Compositional repetition (same framing/composition shape in consecutive shots).
> - Sheet-level rhythm (the storyboard read as a comics page — does it flow?).
> - Storyboard-vs-text mismatch: if the panel doesn't match what the script beat asks for, flag it.
>
> Do NOT critique individual prompt craft — that's the Visual Director's job. Sequence-level only.

### 7. VFX Supervisor Gem (`prompts/vfx_supervisor.system.md`) — multimodal post-render QA

Unlike the rest of the pipeline (text-first, with Continuity having an optional multimodal mode for storyboard review), the VFX Supervisor is **fully multimodal**: it accepts the rendered keyframe images and video clip frames as input and audits them against the Master Character Sheet. Uses Gemini 2.5 Pro multimodal mode.

```python
class CharacterRef(BaseModel):
    character_id: str
    name: str
    description: str                 # "facial bone structure: high cheekbones, oval face, hazel eyes..."
    distinctive_marks: list[str]     # "scar above left eyebrow", "blue denim jacket with rolled sleeves"
    era_constraints: list[str]       # "1543 Krakow: wool doublet, leather boots, no buttons (lace ties)"
    reference_images: list[str]      # paths to ref images (used as multimodal input)

class MasterCharacterSheet(BaseModel):
    project_id: str
    characters: list[CharacterRef]
    locations: list[LocationRef]     # similar shape

class VFXIssue(BaseModel):
    shot_id: str
    category: Literal[
        "character_lock",            # facial structure / eye color / clothing texture drift
        "era_accuracy",              # lighting / props / costume anachronism
        "ai_uncanny",                # technically prompt-correct but feels wrong
        "morphing",                  # objects/people shape-shifting during motion
        "geometry",                  # impossible space / continuity-of-place break
        "lighting_continuity"        # mismatch with adjacent approved shots
    ]
    severity: Severity
    frame_timestamp_s: float | None  # for video clips, where in the clip
    description: str
    suggested_fix: Literal["regenerate_with_new_seed", "regenerate_with_prompt_adjustment", "manual_review", "accept"]
    suggested_prompt_diff: str | None

class VFXReport(BaseModel):
    shot_id: str
    overall_assessment: Literal["approve", "regen", "manual_review"]
    issues: list[VFXIssue]
    summary: str
```

System prompt (sketch):

> You are a senior VFX Supervisor auditing AI-generated images and video clips for consistency and realism.
>
> INPUT: a rendered shot (keyframes + video clip frames), the Master Character Sheet, the locked `ResearchDossier` (era_context for period accuracy), the corresponding storyboard panel (composition reference), and the immediately previous approved shot for continuity reference.
>
> CHECKS:
> - **Character Lock**: compare every visible character against the Master Character Sheet. Flag any drift in facial bone structure, eye color, hairline, distinctive marks, or specified clothing textures (e.g. "blue denim jacket with rolled sleeves"). Cite the specific reference image and the specific deviation.
> - **Era Accuracy**: lighting must match the historical period's available light sources (firelight, oil lamps, sunlight, gas, electric — depending on era). Costume, props, and architecture must match `era_constraints` AND `dossier.era_context.technology_available`. If the dossier says no buttoned doublets in 1480 Krakow, flag any visible buttons.
> - **AI-Uncanny ("Feels Wrong") test**: use human-like intuition to flag frames that technically follow the prompt but feel off — wrong proportions, melted hands, plastic skin, wrong physics, dead eyes.
> - **Morphing**: in video clips, watch for objects or people changing shape, identity, or count during motion.
> - **Lighting Continuity**: compare lighting/color/shadow direction against the previous approved shot. Flag jumps that don't match a story-justified transition.
>
> Output a `VFXReport`. For each issue, suggest a concrete fix (regenerate, prompt adjustment, manual review). Be specific — your suggestions feed an automated regeneration loop.

VFX Supervisor runs as the final gate per shot. Severity policy:
- `block` → auto-queue regeneration with `suggested_fix` applied (max 2 auto-regens per shot before human escalation).
- `warn` → surface in the shot review UI, do not auto-regen.
- `fyi` → log only.

### Orchestrator loop (informational)

```
brief = ProjectBrief(...)                         # set up at project creation
dossier_proposal = ResearchDiscussion(brief)      # interactive chat with Researcher; produces a draft dossier (all items unverified)
dossier = HUMAN_GATE_0(dossier_proposal)          # user CURATES (verify/reject/edit/add assertions) and locks
                                                  # active dossier view = locked version with rejected items filtered out

outline = OutlineDiscussion(brief, dossier)       # chat with Narrator, dossier in context
draft = Narrator(brief, outline, dossier)         # v1 script grounded in dossier
for round in range(MAX_REVISIONS=3):
    critic = Critic(brief, draft, dossier)        # dossier IS ground truth — parallel
    director = Director(brief, draft, dossier)    # parallel
    if critic.overall == "approve" and director.overall == "approve":
        break
    blocking = [i for i in critic.issues + director.notes if i.severity == "block"]
    if not blocking:
        break
    # If Critic blocks on missing dossier coverage, route back to Researcher
    if any(i.category == "uncited_claim" and i.severity == "block" for i in critic.issues):
        dossier = ResearcherExpand(dossier, critic.uncited_claims)
    draft = Narrator(brief, outline, dossier, draft, critic, director)
HUMAN_GATE_1(draft, critic, director)             # human can override approve/revise

timing_plan = TimingPlanner.plan(draft)           # Heuristic in P2, TTS-driven in P3
shotlist = VisualDirector(draft, dossier, style_anchors, timing_plan, asset_library)
continuity_text = Continuity(shotlist, mode="text")    # text-level pre-storyboard review
HUMAN_GATE_2(shotlist, continuity_text)

# Pass 1: Storyboard (cheap pre-render gate)
storyboard_panels = []
for shot in shotlist:
    panel = WorkflowEngine.run("storyboard", shot.storyboard_prompt, fast_model=True)
    storyboard_panels.append(panel)
continuity_visual = Continuity(shotlist, panels=storyboard_panels, mode="multimodal")
HUMAN_GATE_2b(storyboard_panels, continuity_visual)    # human reviews storyboard sheet, can edit prompts

# Pass 2: Full-fidelity render
for shot in shotlist:                             # parallel within concurrency limit
    for attempt in range(MAX_AUTO_REGEN=2):
        keyframes = WorkflowEngine.run("t2i" or "i2i", shot.image_prompt_*)
        clip = WorkflowEngine.run("ti2v" or "flf2v", keyframes, shot.video_motion_prompt)
        vfx = VFXSupervisor(shot, keyframes, clip, master_character_sheet,
                            prev_approved_shot, storyboard_panel=storyboard_panels[shot.idx])
        if vfx.overall_assessment == "approve":
            break
        if vfx.overall_assessment == "regen":
            mutate_seed_or_prompt(shot, vfx.issues)
            continue
        break  # manual_review: surface to user immediately
    HUMAN_GATE_3(shot, vfx)                       # per-shot review UI
```

## Key components

- `apps/orchestrator/` — Gem pipeline driver, approval gate state machine, max-iter loop control, Critic→Researcher feedback routing for uncited-claim blocks.
- `apps/researcher/` — Research Discussion chat handler, Gemini Search-grounded calls, dossier versioning, citation deduplication, ResearchDossier PDF export.
- `apps/workflow_engine/` — Workflow registry (t2i, i2i, ti2v, flf2v), model registry, parameter schemas, ComfyUI JSON template substitution.
- `apps/execution_targets/` — `ExecutionTarget` ABC + `LocalComfyTarget` + `RunPodComfyTarget`. Target router with auto/local/runpod resolution.
- `apps/comfy_client/` — Shared ComfyUI HTTP/WS client used by both targets (job submission, progress streaming, history reconciliation).
- `apps/runpod_manager/` — Pod lifecycle, idle-shutdown, cost accounting (used only by `RunPodComfyTarget`).
- `apps/model_registry/` — Curated model metadata, install/download orchestration to either target's storage, VRAM gating.
- `apps/tts/` — `TTSProvider` ABC + ElevenLabs adapter + F5-TTS adapter + narration timing planner.
- `apps/music/` — `MusicProvider` ABC + Stable Audio Open adapter + per-act cue scheduler.
- `apps/assembler/` — ffmpeg stitching, audio mixing with sidechain ducking, EDL export.
- `apps/character_lora/` — Reference image management, LoRA training job submission (runs as a workflow on `RunPodComfyTarget`), slot management, Master Character Sheet authoring.
- `apps/character_sheet/` — Character Sheet Builder: drives the `turnaround` workflow, manages multi-view reference image storage, feeds Master Character Sheet + IPAdapter ref pool + LoRA training dataset.
- `apps/storyboard/` — Storyboard pass orchestration: invokes the `storyboard` workflow per shot, assembles the Storyboard Sheet, drives Continuity multimodal review, exports Storyboard PDF.
- `apps/vfx_supervisor/` — Multimodal Gemini calls per shot, Master Character Sheet feeding (view-aware), storyboard panel comparison, auto-regen loop with prompt mutation, suggested-fix application.
- `apps/timing/` — `TimingPlanner` ABC + `HeuristicTimingPlanner` (P2) + `TTSTimingPlanner` (P3).
- `apps/failure/` — Centralized failure handler implementing the policy matrix, RunPod auto-shutdown daemon, notification dispatcher.
- `apps/production_types/` — Preset registry, system-prompt templating, brief-schema validation per type.
- `apps/cache/` — Gem call cache (input hash -> output) + GPU job result cache.
- `apps/cost_meter/` — Live cost rollup across Gemini + RunPod + ElevenLabs, project budget caps.
- `frontend/` — Next.js app: project dashboard, script review (diff view), shot grid (approve/regen with per-shot target override), workflow library, model registry page, side-channel runner, live job log, cost meter.

## Phases (5.5-6 month build, ~23 weeks)

**Phase 1 — Foundation (weeks 1-4)**
- FastAPI + SQLModel scaffold; project + episode CRUD; production-type presets (Documentary, Narrative Film, Music Video, Tutorial); auth (single user, API key); SQLite migrations.
- Concrete `ProjectBrief`, `ReferenceDoc`, and `ResearchDossier` schemas. Reference doc ingestion pipeline (PDF→text via pypdf/pdfplumber, MD passthrough, URL fetch with readability, image storage). Auto-summary on ingest for Researcher/Critic grounding economy.
- Gemini client with Pydantic schema enforcement and retry-on-validation-failure (max 3) using Gemini's native JSON mode where supported. Google Search grounding wired in for the Researcher with a domain-priority list (.edu / .gov / .org / scholar.google.com / jstor.org / archive.org preferred).
- System prompts loaded from `prompts/` markdown files, hot-reloadable; per-project overrides via `ProjectBrief.custom_system_prompts`.
- Implement Researcher + Narrator + Critic + Director Gems with caching (input-hash keyed).
- **Research Discussion + Curation mode** (NEW): chat-with-Researcher UI for scoping + a Dossier Curation view for per-claim verification. User can mark each `HistoricalEvent` / `CharacterProfile` / `EraContext` field as verified / rejected / user-edited / needs-more-research, add `UserAssertion` items, and click through to source URLs to verify. Lock requires either every item touched or explicit "Accept All Remaining as Unverified" confirmation. Versioned, audit-tracked.
- **Outline Discussion mode**: chat-with-Narrator UI, with locked dossier in context. User iterates with Narrator on the outline before triggering full script drafting. Discussion transcript is committed to the episode and visible to Critic/Director on revision rounds.
- Critic→Researcher feedback loop: when Critic blocks on missing dossier coverage, the orchestrator routes the unciteable claims back to the Researcher to expand the dossier before the next revision round.
- Minimal Next.js shell: project dashboard + episode dashboard + research discussion chat + dossier viewer (with citation links) + outline discussion chat + script review with diff viewer (citations rendered as hover tooltips on flagged claims).
- Secrets: Gemini API key in OS keyring (`keyring` Python lib) with `.env` fallback for dev.
- Acceptance: end-to-end via UI, can create a project (any production type), upload reference docs, run a research discussion, **curate the dossier** (verify/reject/edit per claim, add user assertions), lock a citation-backed dossier, run an outline discussion grounded in the curated dossier, generate + auto-revise + approve a script with every flagged factual issue traceable to a dossier citation. Rejected dossier items are demonstrably excluded from downstream agent context (verifiable via prompt logging).

**Phase 2 — Workflow Engine + Execution Targets + Storyboard Pass + Basic VFX QA (weeks 5-10)**
- `ExecutionTarget` ABC + both adapters:
  - `LocalComfyTarget`: configurable `base_url` (default `http://127.0.0.1:8188`), Test Connection button, single-instance assumption (app holds exclusive use while running). Health check before submit.
  - `RunPodComfyTarget`: RunPod GraphQL pod lifecycle, idle-shutdown after N min, attach network volume, ComfyUI HTTP/WS, automatic pod-cold-start UX (UI shows "Spinning up GPU... ~60-90s" with progress).
- Target router with auto / local / runpod resolution + per-job override + per-project default.
- Workflow registry with `t2i`, `i2i`, `ti2v`, `flf2v`, **`storyboard`** kinds. Curated ship-list of ComfyUI JSON templates: FLUX dev t2i, FLUX dev i2i, FLUX schnell t2i (used by storyboard pass), LTX-Video ti2v, Wan 2.2 14B ti2v, Wan 2.2 14B flf2v, RealESRGAN upscale, RIFE interp.
- Model registry with metadata + install/download flow. Models can be installed on either target's storage independently. Pinning by `model.id` + `files[].sha256` to keep projects reproducible across model updates.
- `TimingPlanner` ABC + `HeuristicTimingPlanner` (word-count × 150 wpm, weighted by emotional-tone padding for pauses). Produces per-beat duration budgets for Visual Director.
- Job queue (RQ) + WebSocket progress streaming, target-agnostic.
- Job idempotency keys: `sha256(model_id + workflow_template_hash + prompt + seed + params)` so identical resubmissions hit the cache.
- Visual Director Gem produces two-tier shot lists (`storyboard_prompt` + full-fidelity prompts).
- **Storyboard pass**: `storyboard` workflow runs FLUX schnell at ~768x432 with a schematic style prefix; defaults to `LocalComfyTarget` for cost (FLUX schnell fits in 8GB VRAM). All panels assembled into a Storyboard Sheet view in the UI (grid + sequential + PDF export).
- **Continuity Gem (text + multimodal modes)**: text mode reviews ShotList pre-storyboard, multimodal mode reviews storyboard panels post-storyboard for eyeline / 180° rule / comp rhythm.
- **Basic VFX Supervisor**: multimodal Gemini call per fully-rendered shot, returns `VFXReport` with severity. Auto-regen loop (max 2 attempts) on `block` issues. No Master Character Sheet yet — uses just shot text + previous approved shot + storyboard panel for grounding.
- Failure handling: see "Failure Handling Policy" section. Implements the failure taxonomy + retry policy + auto-RunPod-shutdown on hard failures + in-app + desktop notifications.
- UI surfaces: Workflow library (browse/edit/save templates), Models page (install/remove/swap per target), Storyboard sheet view (grid, per-panel re-run, PDF export), Shot grid (per-shot approve/regen + per-shot target override + per-shot VFX flag display + side-by-side panel-vs-render), basic side-channel runner.
- Acceptance:
  - From approved script → shot list → storyboard sheet → human approval → generated keyframes → generated video clips → downloadable per-shot MP4s.
  - Storyboard pass costs <$3 and <45 min wall-clock for a 120-shot episode.
  - User can run a standalone t2i, i2i, ti2v, or storyboard workflow from the side-channel UI on either target.
  - User can swap image model (FLUX dev ↔ FLUX schnell ↔ SDXL) and video model (Wan 2.2 14B ↔ LTX-Video 2B ↔ Hunyuan 1.5) in project settings with no code changes.
  - VFX flagged shots auto-regen up to 2x; users see VFX issues + storyboard reference side-by-side in shot review UI.
  - Hard failures (pod death, ComfyUI error, OOM) trigger user notification AND auto-shutdown of the RunPod instance.

**Phase 3 — Audio + Assembly (weeks 11-14)**
- `TTSProvider` abstract interface + at least two concrete adapters: ElevenLabs (cloud) and F5-TTS (on-pod).
- `MusicProvider` abstract interface + Stable Audio Open adapter (loaded on the same pod as video models). Director Gem's `MusicCue` outputs feed this. Music renders in parallel with image/video generation.
- `TTSTimingPlanner` (real timing from TTS dry-run with word/phoneme markers) added behind the same `TimingPlanner` ABC introduced in Phase 2. Swap via project setting; existing shot lists can be re-timed without re-rendering shots, only re-stitched.
- Per-project TTS provider + voice selection in Settings UI; Narrator voice can be swapped without re-rendering shots. Music provider selectable per-project too.
- ffmpeg stitcher with crossfade hints from runner; audio mix (narration + music bed + SFX) with auto-ducking of music under narration via sidechain compression.
- DaVinci Resolve EDL/XML exporter.
- Acceptance: complete 10-min episode produced end-to-end with narration AND AI-generated music score, via either TTS provider; provider swap requires no code changes; TTSTimingPlanner produces tighter shot durations than HeuristicTimingPlanner, ready for manual polish in Resolve.

**Phase 4 — Character Sheet Builder + LoRAs + Advanced VFX (weeks 15-19)**
- **Character Sheet Builder workflow** (`turnaround` kind):
  - User uploads 1-3 ref images + free-form character description + era constraints.
  - Workflow runs IPAdapter FaceID / PuLID for identity-locked generation across canonical views (front / 3/4 / side / back) + neutral + emotion-set (joy, sorrow, contemplative, tension).
  - Optional Wonder3D / Zero123++ chain for true view-consistent rotation when the character is critical.
  - User reviews the generated sheet in a dedicated Sheet Builder UI; can re-run individual cells with seed/prompt edits.
  - Approved sheet feeds three downstream consumers: Master Character Sheet, IPAdapter ref pool during shot generation, LoRA training dataset.
- LoRA training as a first-class workflow kind on `RunPodComfyTarget` (kohya_ss or similar). Training jobs go through the same engine as generation jobs. Training data prefers the structured turnaround sheet over loose ref uploads.
- Per-project LoRA slot management, hot-load into t2i, ti2v, and turnaround workflows via the model registry.
- **Master Character Sheet** schema fully populated from the Sheet Builder output: per-character description, distinctive marks, era constraints, multi-view reference images keyed by view name.
- **VFX Supervisor upgrade**: now feeds the full Master Character Sheet into the multimodal Gemini call, with view-aware comparison (e.g. "compare this 3/4 generated frame against the 3/4 view from the sheet, not the front view"). Adds explicit per-character / per-location flags. Suggested fixes get smarter (specific prompt diffs, view-corrected ref selection, not just "regenerate").
- Side-channel UI polish: gallery of past runs per workflow kind, prompt history, parameter presets, drag-and-drop image-to-i2i pipe (drop an output into a new i2i job).
- Acceptance:
  - Character Sheet Builder produces an approved multi-view sheet for a character in <10 min and <$3 GPU cost.
  - Trained character LoRA + Master Character Sheet visibly improves consistency across 20+ shots vs IPAdapter-only baseline.
  - VFX Supervisor catches specific clothing/feature drift, picks the correct reference view per shot, and suggests targeted prompt diffs.
  - Side-channel UI is genuinely usable as a daily-driver independent of the documentary pipeline.

**Phase 5 — Polish, cost controls, resumability (weeks 20-23)**
- Live cost meter with project budget caps + automatic pause.
- Full state machine for resumability (pod crash, app restart, laptop sleep).
- Cost alerts and detailed per-Gem / per-shot cost breakdowns.
- Project archival to B2.
- Acceptance: deliberately kill pod mid-batch; app resumes cleanly. Hit budget cap mid-doc; pipeline pauses with clear UI.

**Phase 6 — Optional future v2 hooks (post month 5)**
- Tauri desktop shell.
- Suno/Udio music integration when public APIs land.
- Additional execution targets: Vast.ai, Together.ai, Replicate, etc. (drop-in `ExecutionTarget` adapters).
- Multi-episode batching (queue 4 docs, run overnight).

## File layout (proposed)

```
docstudio/
  backend/
    apps/
      orchestrator/
      workflow_engine/
      execution_targets/
        local_comfy.py
        runpod_comfy.py
      comfy_client/
      runpod_manager/
      model_registry/
      tts/
      music/
      assembler/
      character_lora/
      cache/
      cost_meter/
    schemas/
    db/
    main.py
    pyproject.toml
  frontend/
    app/
      projects/
      episodes/[id]/
        script/
        shots/
        assembly/
      workflows/
        library/
        run/
      models/
      settings/
    components/
    lib/
    package.json
  comfy_workflows/
    t2i/
      flux1-dev.json
      flux1-schnell.json
      sdxl.json
    i2i/
      flux1-dev.json
      sdxl.json
    ti2v/
      ltx-video-2b.json
      wan22-14b.json
      hunyuan-1.5.json
    flf2v/
      wan22-14b.json
    storyboard/
      flux1-schnell.json       # bound to schematic style prefix; cheap pre-render gate
    turnaround/
      ipadapter-faceid.json    # identity-locked multi-view via IPAdapter FaceID / PuLID
      wonder3d.json             # true view-consistent rotation for critical characters
      zero123pp.json
    aux/
      realesrgan_upscale.json
      rife_interp.json
  model_registry/
    flux1-dev.yaml
    flux1-schnell.yaml
    sdxl.yaml
    wan22-14b-fp8.yaml
    wan22-5b.yaml
    ltx-video-2b.yaml
    hunyuan-1.5.yaml
  prompts/
    researcher.system.md
    narrator.system.md
    critic.system.md
    director.system.md
    visual_director.system.md
    continuity.system.md
    vfx_supervisor.system.md
  production_types/
    documentary.yaml         # preset: agent prompts, default workflows, brief schema hints
    narrative_film.yaml
    music_video.yaml
    tutorial.yaml
  docker/
    runpod_comfy/Dockerfile
  docs/
    ARCHITECTURE.md
    RUNPOD_SETUP.md
    LOCAL_COMFY_SETUP.md
    LORA_TRAINING.md
    ADDING_A_MODEL.md
```

## Realistic monthly running cost (4 docs/mo, after build is done)

- Gemini API (2.5 Pro for Narrator/Director, 2.5 Flash for Critic/Visual Director/Continuity, ~50-100 calls/doc with revisions): **$10-30/mo**
- RunPod A100 Community persistent pod (~32-44 hr/mo with auto-shutdown — added ~2hr/mo for music generation via Stable Audio Open): **$50-75/mo**
- TTS — ElevenLabs Creator ($22/mo) **or** F5-TTS on-pod (free, ~1hr/mo of pod time included above): **$0-22/mo**
- Music — Stable Audio Open on-pod (free, included in pod hours above): **$0/mo**
- B2 storage (200 GB archived projects): **$1/mo**
- **Total ongoing: ~$60-130/mo** (low end = F5-TTS + Stable Audio Open all-local, high end = ElevenLabs voice clone + heavy iteration)

## Security & Secrets

**Threat model**: single-user desktop-style app running on the user's own machine. Backend is local Python; frontend is local Next.js. Only outbound calls cross the trust boundary (Gemini, RunPod, ElevenLabs, B2). The app does not host other users' data and is not exposed to the public internet by default.

**Secret types stored**:
- Gemini API key
- RunPod API key
- ElevenLabs API key (when used)
- Backblaze B2 application key + key ID
- ComfyUI auth token (only if user enables ComfyUI API auth — most local installs don't)

**Storage policy**:
- **Primary**: Python `keyring` library, which delegates to the platform credential store:
  - Windows → Windows Credential Manager
  - macOS → macOS Keychain
  - Linux → Secret Service (GNOME Keyring / KWallet) with a fallback to `keyring` cryptfile
- **Dev fallback**: a `.env` file in the project root, gitignored. Loaded only when `APP_ENV=dev` is set. A startup banner warns when running with `.env` instead of keyring.
- **Never**: hardcoded in source, written to logs, written to SQLite, written to project export bundles.

**Frontend exposure rules** (hard rules enforced by the API boundary):
- Frontend never receives raw API keys. The configuration endpoint returns:
  ```json
  { "gemini": { "configured": true, "last_4": "x7Q2" },
    "runpod": { "configured": true, "last_4": "k9F1" },
    "elevenlabs": { "configured": false } }
  ```
- All third-party API calls happen in the backend. The frontend talks to the local FastAPI; FastAPI talks to the cloud APIs.
- Outbound calls use HTTPS only. The HTTP client is configured to refuse plain-HTTP for any of the configured providers.

**Logging policy**:
- A redaction filter on the logger scrubs strings matching API key patterns (Gemini `AIza...`, RunPod, ElevenLabs `sk-...`, B2 application keys) before any log line is written.
- Request bodies sent to cloud providers are NOT logged at default verbosity. Debug logging requires explicit `LOG_LEVEL=DEBUG` AND a `--allow-secret-bodies` flag — guards a foot-gun.

**Network exposure**:
- FastAPI binds to `127.0.0.1:<port>` by default. LAN exposure (`0.0.0.0`) requires an explicit `--bind-lan` flag and prints a warning.
- No reverse proxy, no public TLS — the local network is the trust boundary.

**Key rotation**:
- Settings UI has a "Rotate Key" action per provider. On rotate: write new key to keyring, delete old key, re-test connection, surface success/failure.
- The "Test Connection" button per provider does a minimal authenticated call (Gemini: list models; RunPod: query account; ElevenLabs: get user; B2: authorize_account) and reports the result without leaking the key.

**Project export bundles** (used in B2 archival):
- Project JSON exports DO NOT include API keys, even hashed.
- Database backups DO NOT include the keyring's contents.
- Re-importing a project on a new machine prompts the user to enter their own keys.

**Audit trail**:
- A `secrets_audit.log` (separate from app logs, append-only) records: key set, key rotated, key deleted, key access attempt — with timestamp and the action only, never the key value. Used to surface "your Gemini key was used 47 times today" in the cost meter.

## Failure Handling Policy

Every job submission flows through a centralized failure handler with this policy matrix:

| Failure class | Detection | Strategy | User notification |
| --- | --- | --- | --- |
| ComfyUI node error (bad params) | HTTP 400 / WS error event | Halt job, log, surface to user | In-app toast + persistent issue card |
| ComfyUI OOM | error event with OOM signature | Auto-retry once at lower resolution; if still fails, halt | In-app toast + suggestion to switch target |
| Pod death (no response >120s) | WS disconnect + GraphQL pod status `EXITED` | Mark in-flight jobs as needing reconciliation; auto-shutdown the pod (already dead, just clean up); surface to user | Desktop notification + in-app banner |
| RunPod GraphQL rate limit | HTTP 429 | Exponential backoff (5/15/45 s, max 3 retries) | Silent unless retries exhausted |
| Network drop mid-WebSocket | WS heartbeat timeout (30 s) | Reconnect; reconcile in-flight jobs with ComfyUI `/history` endpoint; resume | Silent unless reconcile fails |
| Pod disk full during model install | install error | Halt install; clear cache; retry once; if still fails, surface | In-app issue card |
| Gemini API error (5xx, rate limit) | HTTP error | Exponential backoff (10/30/90 s, max 3); fall back to cached response if available | Silent unless retries exhausted |
| Gemini schema validation failure | Pydantic ValidationError | Repair retry: feed validation error back to model, max 3 attempts; escalate to human | Surface in approval queue with raw output |
| ElevenLabs 429 / failure | HTTP error | Exponential backoff; if persistent, fall back to F5-TTS adapter automatically | In-app toast |
| VFX Supervisor flags `block` | `vfx.overall_assessment == "regen"` | Auto-regen with suggested fix applied (max 2 attempts) | Visible in shot grid as "regenerating (attempt N/2)" |
| Output produced but visually unusable | User clicks "regen" in shot grid | Manual user-driven regen with optional prompt edit | N/A — user-initiated |

**RunPod auto-shutdown rules** (cost protection):
- Pod idle (no jobs queued) >N min (default 5, configurable per project): auto-shutdown.
- Pod in error state >2 min: auto-shutdown.
- Pod still running with project at budget cap: pause job submission, prompt user to either bump cap or shutdown pod.
- Pod still running but app crashes / closes: lifecycle daemon (background process) detects and shuts pod down within 60 s.
- Hard cap: pod cannot run >M hours per day (default 8, configurable) without explicit user override.

**Notification targets** (configurable per project):
- In-app: always.
- Desktop notification (via OS): on hard failures and long-running job completion.
- Email (optional, post-v1): on overnight batch completions.

## Risks and mitigations

- **Wan 2.2 FLF drift over 100+ shots**: mitigate via per-character LoRA + IPAdapter + style anchor system prompt at the workflow level, not the per-shot prompt. Continuity Gem catches what slips through.
- **Gemini hallucinations in Critic** (false positives/negatives on facts): require Critic to cite source material verbatim from its grounded reference docs; flag uncited claims as low-confidence.
- **Visual Director JSON drift**: strict Pydantic schemas + validation-failure retry loop + JSON mode in Gemini API where supported.
- **RunPod pod death mid-job**: per-job idempotency keys; on reconnect, reconcile in-flight jobs with ComfyUI's history endpoint and resume.
- **Cost runaway**: budget caps at project, episode, and daily levels; pipeline auto-pauses on cap, requires explicit unblock.
- **Character LoRA training is its own rabbit hole**: defer to Phase 4 and ship Phases 1-3 with IPAdapter-only (good enough for ~70% consistency); don't gate v1 on perfect LoRAs.

## Resolved decisions

- **Voice/TTS**: deferred via pluggable `TTSProvider` interface; Phase 3 ships ElevenLabs + F5-TTS adapters, user picks per project.
- **Schemas + system prompts**: drafted in this plan (see "Agent contracts" section). Tunable as markdown under `prompts/` once code starts. Per-project overrides via `ProjectBrief.custom_system_prompts`.
- **Critic + Director**: kept as separate Gems, run in parallel. Critic owns facts, Director owns narrative/pacing AND music cue generation.
- **Music**: AI-generated BGM via pluggable `MusicProvider` interface; Phase 3 ships Stable Audio Open on-pod (free, instrumental-score-friendly). Director Gem generates `MusicCue` specs per act; music renders in parallel with image/video generation. Suno/ElevenLabs Music adapters are post-v1 drop-ins.
- **Asset library scope**: characters + locations only, both episode-scoped (no cross-episode persistence). Each episode runs through one historical period, so no recurring props / motifs / vehicles needed in v1.
- **Workflow engine**: t2i, i2i, ti2v are first-class workflow kinds in the engine, exposed via the side-channel UI. flf2v is internal to the documentary pipeline. All workflows are pluggable per model via the model registry; user can swap image and video models independently per project.
- **Execution targets**: pluggable `ExecutionTarget` interface; ships with `LocalComfyTarget` (user's RTX 4060, single-instance assumption, configurable base_url + Test Connection button) and `RunPodComfyTarget` (A100 80GB). Documentary pipeline defaults to RunPod; side-channel and previews can run local. Per-job override always available.
- **Production types**: app is generic across production types via `ProjectBrief.type` presets (Documentary, Narrative Film, Music Video, Tutorial). Each preset configures Narrator/Critic/Director system prompts, expected brief schema fields, and default workflows.
- **Outline & references**: free-form chat-with-Narrator "Outline Discussion" mode in Phase 1. Reference docs ingested from uploads, URLs, or `/docs` folder. Auto-summarized on ingest; full text loaded into Gemini's 1-2M context (no RAG at v1).
- **Sixth agent: VFX Supervisor**: multimodal post-render QA Gem. Phase 2 ships basic version (no Master Character Sheet); Phase 4 ships full version (Master Character Sheet, targeted prompt diffs, smarter auto-regen).
- **Seventh agent: Researcher**: runs first in the pipeline, Gemini 2.5 Pro with Google Search grounding. Builds a citation-backed `ResearchDossier` (era context, timeline, character profiles, "Reasonable Errors", open questions). Dossier is consumed by Narrator (writing context), Critic (ground truth for fact-checking), Director (alignment with surfaced themes), Visual Director (era-accurate visual prompts), and VFX Supervisor (era_context for accuracy checks). User interacts via a Research Discussion chat mode; "Lock Research" commits a versioned dossier. Critic-blocked uncited claims auto-route back to the Researcher to expand the dossier. Phase 1.
- **User curation of dossier**: every dossier item carries a `verification_status` (`unverified` / `verified` / `rejected` / `needs_more_research` / `user_edited`). User curates each item in the Dossier Curation view before locking. Rejected items are filtered out of downstream agent context. User can add `UserAssertion` items directly. Dossier cannot be locked until every item has been touched (or user explicitly accepts remaining-as-unverified). The Researcher proposes; the user disposes.
- **Secrets & security**: all API keys (Gemini, RunPod, ElevenLabs, B2) stored in OS keyring (Windows Credential Manager / macOS Keychain / Linux Secret Service via Python `keyring`) with `.env` dev fallback. Frontend never receives raw keys (only `{configured: bool, last_4: "..."}`). All cloud calls HTTPS-only; logger has redaction filter for API key patterns; FastAPI binds to `127.0.0.1` by default. Key rotation + Test Connection in the Settings UI. Project export bundles never contain keys. See dedicated "Security & Secrets" section.
- **TTS-timing inversion**: solved via `TimingPlanner` ABC. Phase 2 ships `HeuristicTimingPlanner` (word-count × 150 wpm); Phase 3 ships `TTSTimingPlanner` (real per-phoneme timing). Same interface, hot-swappable per project.
- **Failure handling**: formal failure taxonomy + retry policy + auto-RunPod-shutdown documented in dedicated section. User notified on hard failures via in-app + desktop notification.
- **Storyboard pass**: low-fidelity pre-render gate (FLUX schnell, ~$2/episode, ~30-45 min) catches composition errors before the expensive full-fidelity render. Implemented as a new `storyboard` workflow kind + a `storyboard_prompt` field on `Shot` + a multimodal mode on the Continuity Gem. NOT a 7th agent — the Visual Director simply outputs two-tier prompts. Phase 2.
- **Character turnaround sheets**: new `turnaround` workflow kind backed by IPAdapter FaceID / PuLID + optional Wonder3D for view-consistent rotation. Sheet Builder UI generates multi-view + multi-expression sheets that simultaneously feed Master Character Sheet, IPAdapter ref pool, and LoRA training data. Replaces "20-50 loose ref images" as the canonical character-asset shape. Phase 4.

## Things explicitly NOT in this plan (acknowledged but out of scope)

- Local generation on the RTX 4060 for **documentary-grade production** (it's a fast-preview / side-channel target only — the constraints established earlier still hold).
- Real-time collaborative editing.
- Web-hosted multi-tenant SaaS.
- Cross-episode asset persistence (recurring characters, props, vehicles, motifs).
- Direct Resolve plugin integration (we export EDL/XML; Resolve picks it up).
- Model fine-tuning beyond per-character LoRAs (no full Wan/FLUX retraining).