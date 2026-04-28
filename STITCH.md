# Segment Stitching Guide

Use this when TI2V is generated as multiple short MP4 segments.

## Requirements

- `ffmpeg` and `ffprobe` in PATH
- segment files in `outputs/` (or your configured folder)

## File naming convention

The runner now emits unique segment prefixes when `TI2V segments > 1`, for example:

- `run_20260427_130501_seg01_00001.mp4`
- `run_20260427_130612_seg02_00001.mp4`
- `run_20260427_130725_seg03_00001.mp4`

Default config expects:

- glob: `run_*_seg*.mp4`
- segment regex: `_seg(?<seg>\d+)\.mp4$`

## Config

Edit `tools/stitch_config.example.json`:

- `mode`: `concat` | `overlap` | `crossfade`
- `input_dir`: where segment MP4 files live
- `output_file`: final stitched MP4 path
- `glob`: file match pattern
- `segment_regex`: sort key extractor (named capture `seg`)
- `fps`: used by crossfade duration math
- `overlap_frames`: used by overlap/crossfade modes

## Run

From project root:

- `powershell -ExecutionPolicy Bypass -File .\tools\stitch_segments.ps1`

Override mode quickly:

- `powershell -ExecutionPolicy Bypass -File .\tools\stitch_segments.ps1 -Mode concat`
- `powershell -ExecutionPolicy Bypass -File .\tools\stitch_segments.ps1 -Mode overlap -OverlapFrames 2`
- `powershell -ExecutionPolicy Bypass -File .\tools\stitch_segments.ps1 -Mode crossfade -OverlapFrames 2 -Fps 16`

## Modes explained

- `concat`  
  Joins segments directly. Fastest. No seam smoothing.

- `overlap`  
  Trims first `overlap_frames` from every segment except the first, then concatenates.  
  Good when neighboring segments duplicate motion.

- `crossfade`  
  Uses `xfade` to blend seams for `overlap_frames / fps` seconds.  
  Smoothest seams, but can ghost if adjacent segments diverge too much.

## Recommendation for your Wan TI2V workflow

- Start with `concat` for quick validation.
- Move to `overlap` (`1-2` frames) when you see duplicated motion at joins.
- Use `crossfade` (`1-2` frames) for visible hard cuts.
- Keep adjacent segment prompts/seeds/settings stable to reduce seam mismatch.
