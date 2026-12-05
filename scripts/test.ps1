#Requires -Version 5.1
<#
.SYNOPSIS
    Build (optionally) and run the Aurora UI CTest suite.

.DESCRIPTION
    Invokes scripts/build.ps1 for the selected preset, then runs
    `ctest --preset <Preset> --output-on-failure` from the repository root.
    Use -NoBuild to run the existing build directory without rebuilding.
    Exits with a non-zero code when the build or any test fails.

.PARAMETER Preset
    CMake preset whose tests should run: msvc (default) or msvc-release.

.PARAMETER NoBuild
    Skip the build step and run CTest on the existing build/<Preset> directory.

.PARAMETER TestFilter
    Optional regular expression forwarded to CTest as -R (test name filter).

.EXAMPLE
    .\scripts\test.ps1

.EXAMPLE
    .\scripts\test.ps1 -NoBuild -TestFilter aurora

.EXAMPLE
    .\scripts\test.ps1 -Preset msvc-release
#>
[CmdletBinding()]
param(
    [ValidateSet('msvc', 'msvc-release')]
    [string] $Preset = 'msvc',

    [switch] $NoBuild,

    [string] $TestFilter = ''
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

if (-not (Get-Command -Name 'ctest' -ErrorAction SilentlyContinue)) {
    Exit-WithError 'ctest was not found in PATH. Install CMake >= 3.25 and open a new shell.'
}

Write-Step "Aurora UI tests (preset: $Preset)"

if (-not $NoBuild) {
    $buildScript = Join-Path -Path $PSScriptRoot -ChildPath 'build.ps1'
    if (-not (Test-Path -LiteralPath $buildScript)) {
        Exit-WithError "build script not found: $buildScript"
    }
    Write-Step "building first: scripts/build.ps1 -Preset $Preset"
    & $buildScript -Preset $Preset
    if ($LASTEXITCODE -ne 0) {
        Exit-WithError "build failed (exit code $LASTEXITCODE); tests were not run."
    }
}
elseif (-not (Test-Path -LiteralPath (Join-Path -Path $buildDirectory -ChildPath 'CTestTestfile.cmake'))) {
    Exit-WithError "build directory '$buildDirectory' is not configured. Run .\scripts\build.ps1 -Preset $Preset (or omit -NoBuild)."
}

$ctestArguments = @('--preset', $Preset, '--output-on-failure')
if ($TestFilter -ne '') {
    Write-Step "test filter: $TestFilter"
    $ctestArguments += @('-R', $TestFilter)
}

$testExitCode = 0
Push-Location -LiteralPath $repositoryRoot
try {
    Write-Step "ctest $($ctestArguments -join ' ')"
    & ctest @ctestArguments
    $testExitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}

if ($testExitCode -ne 0) {
    Write-Host "ERROR: tests failed (exit code $testExitCode)." -ForegroundColor Red
    exit 1
}

Write-Host ''
Write-Step 'all tests passed'
exit 0


