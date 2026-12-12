# P18 performance regression gate.
#
# Thresholds are deliberately generous relative to the optimized baseline so
# loaded CI machines do not cause false failures while still catching large
# regressions (for example losing the text raster cache).
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild,
    [double]$MaxPaintTextUs = 4500.0,
    [double]$MaxRawTextUs = 6000.0,
    [double]$MaxPaintUs = 4500.0,
    [double]$MaxWideTableMs = 15.0,
    [switch]$Advisory
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$buildDir = Join-Path $root "build/$Preset"
if (!(Select-String "$buildDir/CMakeCache.txt" -Pattern '^CMAKE_BUILD_TYPE:STRING=Release$')) {
    throw "bench-gate requires Release"
}
if (-not $SkipBuild) {
    cmake --build $buildDir --target aurora_benchmarks render_benchmark
    if ($LASTEXITCODE -ne 0) { throw "benchmark build failed" }
}
$bench = Join-Path $buildDir "bin/aurora_benchmarks.exe"
if (-not (Test-Path $bench)) { throw "benchmark executable missing: $bench" }
$output = & $bench 2>&1
if ($LASTEXITCODE -ne 0) { throw "benchmark run failed" }

function Assert-Median([double]$Median, [string]$Raw, [string]$Name) {
    $samples = [double[]]($Raw -split ',')
    [Array]::Sort($samples)
    if ($samples.Count -lt 5 -or ($samples.Count % 2) -ne 1 -or $samples[0] -le 0 -or
        $samples[($samples.Count - 1) / 2] -ne $Median) {
        throw "bench-gate: invalid median for $Name"
    }
}
$results = @{}
foreach ($line in $output) {
    if ($line -match '^(?<name>\S+)\s+\d+ ops\s+[\d.]+ ms\s+(?<us>[\d.]+) us/op samples_us=(?<raw>\d+\.\d+(?:,\d+\.\d+){4,})$') {
        $results[$Matches.name] = $Matches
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
        throw "bench-gate: missing scenario $name"
    }
    $actual = [double]$results[$name].us
    Assert-Median $actual $results[$name].raw $name
    Write-Host "$name samples_us=$($results[$name].raw)"
    $limit = $checks[$name]
    if ($actual -gt $limit) {
        Write-Host "bench-gate: $name ${actual} us/op > ${limit} us/op"
        $failed = $true
    } else {
        Write-Host "bench-gate: $name ${actual} us/op <= ${limit} us/op"
    }
}
$render = & "$buildDir/bin/render_benchmark.exe" 2>&1
if ($LASTEXITCODE) { throw "render benchmark failed" }
$line = @($render | Where-Object { $_ -like "wide_table_columns=30 *" })
if ($line.Count -ne 1 -or $line[0] -notmatch '^wide_table_columns=30 render_ms=(\d+\.\d+) samples_ms=(\d+\.\d+(?:,\d+\.\d+){4,})$') {
    throw "bench-gate: missing wide table measurements"
}
$median = [double]$Matches[1]
Assert-Median $median $Matches[2] "wide_table_columns=30"
Write-Host $line[0]
if ($median -gt $MaxWideTableMs) {
    Write-Host "bench-gate: wide table $median ms > $MaxWideTableMs ms"
    $failed = $true
}
if ($failed) {
    if ($Advisory) { Write-Warning "Shared runner timing exceeded a limit"; return }
    throw "bench-gate failed"
}
Write-Host "bench-gate passed"
