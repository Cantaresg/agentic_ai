# Points to Look Out For

Issues that commonly bite ComfyUI API clients and 8 GB VRAM laptops. Use this as a pre-mortem while designing and testing.

## Backend and versioning

- **ComfyUI API drift**: Endpoint shapes and history payloads can change across ComfyUI versions. Pin a known-good version in docs and re-verify after upgrades.
- **Custom node updates**: TeaCache or Wan nodes may rename inputs. Treat workflow JSON as **versioned** (`workflow_image_v1.json`) and test after Manager updates.
- **Missing nodes on load**: If a template references a node type that is not installed, ComfyUI fails at queue time—surface the server error text in your logs.

## VRAM and performance (RTX 4060 laptop)

- **OOM during decode or temporal stacks**: Video is especially sensitive; keep initial resolutions conservative.
- **Concurrent jobs**: Two `/prompt` submissions can contend for VRAM; default to **one** active generation unless you measure headroom.
- **TeaCache**: Keep enabled in the **video** template as intended; verify it is actually active in the graph (not just installed).
- **Thermal / power**: Laptops throttle; wall-clock time varies batch to batch.

## Networking and I/O

- **Large video artifacts**: Prefer streaming download to disk; avoid holding full MP4 in RAM.
- **Localhost only**: If you ever expose ComfyUI beyond localhost, treat it as **high risk** (arbitrary code execution surface via custom nodes)—do not expose by default.
- **Timeouts**: Video runs long; HTTP client timeouts must be generous or disabled for long polls with a separate watchdog.

## Workflow patching

- **JSON shape bugs**: A wrong nested path silently drops prompts into the wrong node or leaves defaults—add a **dry-run** mode that prints resolved node inputs before submit (optional dev flag).
- **Seeds**: Some graphs use multiple RNG sources; document which nodes your patch touches.

## Windows-specific

- **Path separators**: Use UTF-8 aware path APIs; avoid mixing narrow strings with international usernames.
- **Antivirus**: Real-time scanning on output folders can slow writes and lock files briefly.

## Legal and distribution

- **Model licenses**: HF model cards have usage restrictions; your app docs should link to them and avoid redistributing weights.
- **Third-party nodes**: License compatibility if you ship a commercial product.

## Testing without a GPU CI

- **Automated tests**: Mock `IHttpClient` with canned JSON for `ComfyClient` logic; reserve live GPU tests for manual nightly runs.
