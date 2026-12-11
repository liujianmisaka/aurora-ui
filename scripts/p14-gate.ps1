# P14 gate: shared DLL package + consumers + render/print benchmark smoke.
param(
    [string]$SharedBuildDir = "build/p14-shared",
    [string]$SharedInstallDir = "dist-p14-shared",
    [string]$ConsumerBuildRoot = "build/p14-shared-consumers",
    [string]$RenderPreset = "msvc-release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$toolchain = (Resolve-Path "cmake/msvc-toolchain.cmake").Path

if (Test-Path $SharedBuildDir) { Remove-Item -Recurse -Force $SharedBuildDir }
if (Test-Path $SharedInstallDir) { Remove-Item -Recurse -Force $SharedInstallDir }
cmake -S . -B $SharedBuildDir -G Ninja `
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" `
    -DCMAKE_BUILD_TYPE=Release `
    -DAURORA_BUILD_SHARED=ON `
    -DAURORA_BUILD_EXAMPLES=OFF `
    -DAURORA_BUILD_TESTS=OFF `
    -DAURORA_BUILD_BENCHMARKS=OFF
if ($LASTEXITCODE -ne 0) { throw "shared configure failed" }
cmake --build $SharedBuildDir --target aurora aurora_abi
if ($LASTEXITCODE -ne 0) { throw "shared build failed" }
cmake --install $SharedBuildDir --prefix $SharedInstallDir
if ($LASTEXITCODE -ne 0) { throw "shared install failed" }

& (Join-Path $root "scripts/test-shared-consumer.ps1") `
    -InstallDir $SharedInstallDir `
    -BuildRoot $ConsumerBuildRoot
if ($LASTEXITCODE -ne 0) { throw "shared consumers failed" }

$render = Join-Path $root "build/$RenderPreset/bin/render_benchmark.exe"
if (-not (Test-Path $render)) {
    throw "render_benchmark not built; build $RenderPreset first"
}
$benchmarkOutput = & $render 2>&1
if ($LASTEXITCODE -ne 0) { throw "render benchmark failed" }
$printLine = $benchmarkOutput | Where-Object { $_ -match "print_pages=" } | Select-Object -Last 1
$tableLine = $benchmarkOutput | Where-Object { $_ -match "large_table_rows=" } | Select-Object -Last 1
$wideTableLine = $benchmarkOutput | Where-Object { $_ -match "wide_table_columns=" } | Select-Object -Last 1
$d2dLine = $benchmarkOutput | Where-Object { $_ -match "d2d_widgets=" } | Select-Object -Last 1
$largeCanvasLine = $benchmarkOutput | Where-Object { $_ -match "large_canvas=" } | Select-Object -Last 1
$effectLine = $benchmarkOutput | Where-Object { $_ -match "d2d_effect=" } | Select-Object -Last 1

$metrics = [ordered]@{
    sharedConsumers = "ok"
    largeTable = ($tableLine -replace "large_table_rows=100000 ", "")
    wideTable = $wideTableLine
    print = ($printLine -replace "print_pages=", "print_pages=")
    d2d = $d2dLine
    largeCanvas = $largeCanvasLine
    effect = $effectLine
}
$report = [ordered]@{
    generatedAt = (Get-Date -Format o)
    preset = $RenderPreset
    metrics = $metrics
    raw = $benchmarkOutput
}
$report | ConvertTo-Json -Depth 5 | Set-Content "build/p14-gate.json" -Encoding utf8

Write-Host "P14 gate passed"
Write-Host "  shared consumers: ok"
Write-Host "  $tableLine"
Write-Host "  $wideTableLine"
Write-Host "  $printLine"
Write-Host "  $d2dLine"
Write-Host "  $largeCanvasLine"
Write-Host "  $effectLine"
Write-Host "  report: build/p14-gate.json"
