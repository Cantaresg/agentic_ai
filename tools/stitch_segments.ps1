param(
    [string]$ConfigPath = "tools/stitch_config.example.json",
    [string]$Mode,
    [string]$InputDir,
    [string]$OutputFile,
    [string]$Glob,
    [double]$Fps,
    [int]$OverlapFrames
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

function Require-Tool {
    param([string]$Tool)
    if (-not (Get-Command $Tool -ErrorAction SilentlyContinue)) {
        throw "Required tool not found in PATH: $Tool"
    }
}

function Resolve-Value {
    param($CliValue, $ConfigValue, $DefaultValue)
    if ($null -ne $CliValue -and "$CliValue" -ne "") { return $CliValue }
    if ($null -ne $ConfigValue -and "$ConfigValue" -ne "") { return $ConfigValue }
    return $DefaultValue
}

function Sort-SegmentFiles {
    param(
        [System.IO.FileInfo[]]$Files,
        [string]$RegexPattern
    )
    if ([string]::IsNullOrWhiteSpace($RegexPattern)) {
        return $Files | Sort-Object Name
    }

    $indexed = foreach ($f in $Files) {
        $m = [regex]::Match($f.Name, $RegexPattern)
        if ($m.Success) {
            $idx = $null
            if ($m.Groups["seg"] -and $m.Groups["seg"].Success) {
                [void][int]::TryParse($m.Groups["seg"].Value, [ref]$idx)
            } elseif ($m.Groups.Count -ge 2) {
                [void][int]::TryParse($m.Groups[1].Value, [ref]$idx)
            }
            if ($null -eq $idx) { $idx = [int]::MaxValue }
            [pscustomobject]@{ Index = $idx; Name = $f.Name; File = $f }
        } else {
            [pscustomobject]@{ Index = [int]::MaxValue; Name = $f.Name; File = $f }
        }
    }
    return ($indexed | Sort-Object Index, Name | ForEach-Object { $_.File })
}

function Invoke-Ffmpeg {
    param([string[]]$Args)
    & ffmpeg @Args
    if ($LASTEXITCODE -ne 0) {
        throw "ffmpeg failed with exit code $LASTEXITCODE"
    }
}

function Get-VideoDurationSec {
    param([string]$Path)
    $out = & ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 -- "$Path"
    if ($LASTEXITCODE -ne 0) {
        throw "ffprobe failed for $Path"
    }
    return [double]::Parse($out.Trim(), [System.Globalization.CultureInfo]::InvariantCulture)
}

Require-Tool "ffmpeg"
Require-Tool "ffprobe"

if (-not (Test-Path -LiteralPath $ConfigPath)) {
    throw "Config not found: $ConfigPath"
}

$config = Get-Content -LiteralPath $ConfigPath -Raw | ConvertFrom-Json

$mode = (Resolve-Value $Mode $config.mode "concat").ToString().ToLowerInvariant()
$inputDir = Resolve-Value $InputDir $config.input_dir ".\outputs"
$outputFile = Resolve-Value $OutputFile $config.output_file ".\outputs\stitched.mp4"
$globPattern = Resolve-Value $Glob $config.glob "run_*_seg*.mp4"
$fpsValue = [double](Resolve-Value $Fps $config.fps 16)
$overlap = [int](Resolve-Value $OverlapFrames $config.overlap_frames 0)
$regexPattern = ""
if ($null -ne $config.segment_regex) { $regexPattern = $config.segment_regex.ToString() }

if (-not (Test-Path -LiteralPath $inputDir)) {
    throw "Input directory not found: $inputDir"
}

$all = Get-ChildItem -LiteralPath $inputDir -File -Filter $globPattern
if ($all.Count -lt 2) {
    throw "Need at least 2 segment files. Found: $($all.Count) using pattern '$globPattern' in '$inputDir'"
}

$segments = Sort-SegmentFiles -Files $all -RegexPattern $regexPattern
Write-Host "Segments found:" -ForegroundColor Cyan
$segments | ForEach-Object { Write-Host " - $($_.Name)" }

$outDir = Split-Path -Parent $outputFile
if (-not [string]::IsNullOrWhiteSpace($outDir)) {
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
}

if ($mode -eq "concat") {
    $listPath = Join-Path $inputDir "_concat_list.txt"
    $lines = $segments | ForEach-Object { "file '$($_.FullName.Replace("'", "''"))'" }
    Set-Content -LiteralPath $listPath -Value $lines -Encoding UTF8
    Invoke-Ffmpeg @("-y", "-f", "concat", "-safe", "0", "-i", $listPath, "-c", "copy", $outputFile)
    Write-Host "Done (concat): $outputFile" -ForegroundColor Green
    exit 0
}

if ($overlap -le 0) {
    throw "Modes '$mode' require overlap_frames > 0."
}

if ($mode -eq "overlap") {
    $tmpDir = Join-Path $inputDir "_trimmed_segments"
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null
    $trimmed = @()
    for ($i = 0; $i -lt $segments.Count; $i++) {
        $src = $segments[$i].FullName
        $dst = Join-Path $tmpDir ("trim_{0:D3}.mp4" -f $i)
        if ($i -eq 0) {
            Copy-Item -LiteralPath $src -Destination $dst -Force
        } else {
            Invoke-Ffmpeg @("-y", "-i", $src, "-vf", "select='gte(n,$overlap)'", "-vsync", "vfr", "-af", "aselect='gte(n,0)'", $dst)
        }
        $trimmed += (Get-Item -LiteralPath $dst)
    }
    $listPath = Join-Path $tmpDir "_concat_list.txt"
    $lines = $trimmed | ForEach-Object { "file '$($_.FullName.Replace("'", "''"))'" }
    Set-Content -LiteralPath $listPath -Value $lines -Encoding UTF8
    Invoke-Ffmpeg @("-y", "-f", "concat", "-safe", "0", "-i", $listPath, "-c:v", "libx264", "-pix_fmt", "yuv420p", $outputFile)
    Write-Host "Done (overlap trim + concat): $outputFile" -ForegroundColor Green
    exit 0
}

if ($mode -eq "crossfade") {
    $fadeSec = [double]$overlap / [double]$fpsValue
    if ($fadeSec -le 0.0) {
        throw "Invalid fade duration from overlap_frames/fps."
    }

    $ffInputs = @()
    foreach ($f in $segments) {
        $ffInputs += @("-i", $f.FullName)
    }

    # Build xfade chain: [0:v][1:v]xfade=... then fold in segment 3..N
    $durations = $segments | ForEach-Object { Get-VideoDurationSec -Path $_.FullName }
    $offset = [Math]::Max(0.0, $durations[0] - $fadeSec)
    $parts = @()
    $parts += "[0:v][1:v]xfade=transition=fade:duration=$fadeSec`:offset=$offset[v1]"
    for ($i = 2; $i -lt $segments.Count; $i++) {
        $offset = $offset + [Math]::Max(0.0, $durations[$i - 1] - $fadeSec)
        $parts += "[v$($i-1)][$i`:v]xfade=transition=fade:duration=$fadeSec`:offset=$offset[v$i]"
    }
    $lastLabel = "[v$($segments.Count - 1)]"
    $filter = ($parts -join ";")

    $args = @("-y") + $ffInputs + @(
        "-filter_complex", $filter,
        "-map", $lastLabel,
        "-r", "$fpsValue",
        "-c:v", "libx264",
        "-pix_fmt", "yuv420p",
        $outputFile
    )
    Invoke-Ffmpeg $args
    Write-Host "Done (crossfade): $outputFile" -ForegroundColor Green
    exit 0
}

throw "Unsupported mode '$mode'. Use: concat, overlap, or crossfade."
