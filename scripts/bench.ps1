# Runs the Aurora UI micro-benchmarks for a build preset.
#
#   .\scripts\bench.ps1                 # build+run debug
#   .\scripts\bench.ps1 -Preset msvc-release # build+run release (recommended)
#   .\scripts\bench.ps1 -NoBuild        # run the existing binary
param(
    [ValidateSet('msvc', 'msvc-release')]
    [string]$Preset = 'msvc-release',
    [switch]$NoBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    if (-not $NoBuild) {
        cmake --build --preset $Preset --target aurora_benchmarks
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    $exe = Join-Path $root "build\$Preset\bin\aurora_benchmarks.exe"
    if (-not (Test-Path $exe)) {
        Write-Error "benchmark binary not found: $exe (build it first or omit -NoBuild)"
        exit 1
    }
    & $exe
    exit $LASTEXITCODE
} finally {
    Pop-Location
}


