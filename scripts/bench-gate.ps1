# P16 performance regression gate.
#
# Thresholds are deliberately generous relative to the optimized baseline so
# loaded CI machines do not cause false failures while still catching large
# regressions (for example losing the text raster cache).
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild,
    [double]$MaxPaintTextUs = 4500.0,
    [double]$MaxRawTextUs = 6000.0,
    [double]$MaxPaintUs = 4500.0
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$buildDir = Join-Path $root "build/$Preset"
if (-not $SkipBuild) {
    cmake --build $buildDir --target aurora_benchmarks
    if ($LASTEXITCODE -ne 0) { throw "benchmark build failed" }
}
$bench = Join-Path $buildDir "bin/aurora_benchmarks.exe"
if (-not (Test-Path $bench)) { throw "benchmark executable missing: $bench" }
$output = & $bench 2>&1
if ($LASTEXITCODE -ne 0) { throw "benchmark run failed" }

$results = @{}
foreach ($line in $output) {
    if ($line -match '^(?<name>\S+)\s+\d+ ops\s+[\d.]+ ms\s+(?<us>[\d.]+) us/op') {
        $results[$Matches.name] = [double]$Matches.us
    }
}

$checks = [ordered]@{
    paint_text_only = $MaxPaintTextUs
    raw_500_draw_text = $MaxRawTextUs
    paint_only_1x = $MaxPaintUs
}
$failed = $false
foreach ($name in $checks.Keys) {
    if (-not $results.ContainsKey($name)) {
        Write-Host "bench-gate: missing scenario $name"
        $failed = $true
        continue
    }
    $actual = $results[$name]
    $limit = $checks[$name]
    if ($actual -gt $limit) {
        Write-Host "bench-gate: $name ${actual} us/op > ${limit} us/op"
        $failed = $true
    } else {
        Write-Host "bench-gate: $name ${actual} us/op <= ${limit} us/op"
    }
}
if ($failed) { exit 1 }
Write-Host "bench-gate passed"
