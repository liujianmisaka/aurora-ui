#Requires -Version 5.1
<#
.SYNOPSIS
    Configure and build Aurora UI with a CMake preset.

.DESCRIPTION
    Runs `cmake --preset <Preset>` and `cmake --build --preset <Preset>` from the
    repository root. The root is resolved relative to this script, so the script
    can be launched from any working directory. Exits with a non-zero code when
    configuring or building fails, which makes it safe to call from other
    scripts and CI.

.PARAMETER Preset
    CMake configure/build preset: debug (default) or release.

.PARAMETER Clean
    Delete build/<Preset> before configuring.

.EXAMPLE
    .\scripts\build.ps1

.EXAMPLE
    .\scripts\build.ps1 -Preset release

.EXAMPLE
    .\scripts\build.ps1 -Preset debug -Clean
#>
[CmdletBinding()]
param(
    [ValidateSet('debug', 'release')]
    [string] $Preset = 'debug',

    [switch] $Clean
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Write-Step {
    param([string] $Message)
    Write-Host "==> $Message" -ForegroundColor Cyan
}

function Exit-WithError {
    param([string] $Message)
    Write-Host "ERROR: $Message" -ForegroundColor Red
    exit 1
}

$repositoryRoot = [System.IO.Path]::GetFullPath((Join-Path -Path $PSScriptRoot -ChildPath '..'))
$buildDirectory = Join-Path -Path $repositoryRoot -ChildPath (Join-Path -Path 'build' -ChildPath $Preset)

if (-not (Test-Path -LiteralPath (Join-Path -Path $repositoryRoot -ChildPath 'CMakePresets.json'))) {
    Exit-WithError "CMakePresets.json was not found under '$repositoryRoot'. Run the script from the repository checkout."
}
if (-not (Get-Command -Name 'cmake' -ErrorAction SilentlyContinue)) {
    Exit-WithError 'cmake was not found in PATH. Install CMake >= 3.25 and open a new shell.'
}
if (-not (Get-Command -Name 'ninja' -ErrorAction SilentlyContinue)) {
    Write-Warning 'ninja was not found in PATH. The CMake presets use the Ninja generator; configure will probably fail.'
}
if (-not (Get-Command -Name 'g++' -ErrorAction SilentlyContinue)) {
    Write-Warning 'g++ was not found in PATH. The CMake presets use MinGW-w64 GCC (>= 14) and set CMAKE_CXX_COMPILER to g++.'
}

Write-Step "Aurora UI build (preset: $Preset)"
Write-Step "repository root: $repositoryRoot"

if ($Clean -and (Test-Path -LiteralPath $buildDirectory)) {
    Write-Step "removing build directory: $buildDirectory"
    Remove-Item -LiteralPath $buildDirectory -Recurse -Force
}

$exitCode = 0
Push-Location -LiteralPath $repositoryRoot
try {
    Write-Step "configure: cmake --preset $Preset"
    & cmake --preset $Preset
    $configureExitCode = $LASTEXITCODE
    if ($configureExitCode -ne 0) {
        Write-Host "ERROR: CMake configure failed (exit code $configureExitCode)." -ForegroundColor Red
        $exitCode = 1
    }
    else {
        Write-Step "build: cmake --build --preset $Preset"
        & cmake --build --preset $Preset
        $buildExitCode = $LASTEXITCODE
        if ($buildExitCode -ne 0) {
            Write-Host "ERROR: build failed (exit code $buildExitCode)." -ForegroundColor Red
            $exitCode = 1
        }
    }
}
finally {
    Pop-Location
}

if ($exitCode -ne 0) {
    exit $exitCode
}

Write-Host ''
Write-Step 'build succeeded'
Write-Host "  binaries: $(Join-Path -Path $buildDirectory -ChildPath 'bin')"
Write-Host "  library : $(Join-Path -Path $buildDirectory -ChildPath 'lib')"
exit 0
