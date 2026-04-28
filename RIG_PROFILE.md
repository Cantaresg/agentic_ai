# Rig Profile and Optimization Notes

## System Snapshot

- Device: ASUS TUF Gaming F16 `FX607JVR`
- OS: Windows 11 Pro `10.0.26100`
- CPU: Intel Core i9-14900HX (24C/32T)
- RAM: 32 GB
- GPU (iGPU): Intel UHD Graphics
- GPU (dGPU): NVIDIA GeForce RTX 4060 Laptop GPU

## Practical Assumptions for Local AI Video

- Treat this rig as a **mid-high laptop AI setup**.
- RTX 4060 Laptop is typically an 8 GB VRAM class GPU; optimize for that budget first.
- Keep workloads on NVIDIA GPU only (avoid Intel iGPU for generation tasks).

## Stability Matrix Video Priority (Non-Wan)

1. **LTX-Video** (best balance of quality/speed/VRAM for this rig)
2. CogVideoX variants (only with conservative settings)
3. Hunyuan/Mochi (generally too heavy for comfortable local runs on this class)

## Safe Starting Presets (RTX 4060 Laptop)

### Preset A: Fast Preview
- Resolution: `512x320` or `576x320`
- Frames: `16`
- FPS: `12-16`
- Steps: `12-18`
- CFG: `4.5-6`
- Use case: prompt iteration and motion checking

### Preset B: Balanced Quality
- Resolution: `640x360` or `704x384`
- Frames: `24`
- FPS: `16`
- Steps: `18-28`
- CFG: `5-7`
- Use case: shareable short clips with manageable render time

### Preset C: Quality Push (if stable)
- Resolution: `768x432`
- Frames: `24-32`
- FPS: `16`
- Steps: `24-32`
- CFG: `5-7`
- Use case: final output attempts; expect slower renders

## VRAM/Performance Guardrails

- Close browsers/games before generation to free VRAM.
- Run one generation job at a time.
- Prefer shorter clips first, then scale frames/resolution.
- If OOM/crash happens: reduce in this order:
  1) Frames
  2) Resolution
  3) Steps
- Avoid jumping to high CFG; it can increase instability/flicker.

## Workflow Recommendation

1. Generate at fast preview preset.
2. Keep seed and prompt, then bump to balanced preset.
3. Only run quality push after a motion-stable prompt is found.

## Next Data to Add (Optional)

For tighter optimization, add:
- exact detected VRAM from `nvidia-smi`
- preferred model list actually installed in Stability Matrix
- average generation times per preset
- thermal behavior (if laptop throttles during long runs)

## This repo runner (agentic AI Studio / `agentic_ai`)

- `Timeout: 0` means **no client-side wait limit** (long Wan runs will not be cut off by the runner).
- For `ti2v`, you can set **TI2V segments** to run multiple **shorter** MP4 exports back-to-back.
- **Overlap frames** is recorded as a **stitching hint** (trim/cross-fade in your editor). True latent continuation across segments requires a Comfy graph that feeds the last frame / latents into the next segment (this runner does not do that automatically yet).
- Wan 2.2 graphs often drive total frames from **`WanFrames` + `PowerSplineEditor`**, not only `num_fields` in a single node, so the runner also patches those when present in the template JSON.
