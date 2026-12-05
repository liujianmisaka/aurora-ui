#Requires -Version 5.1
<#
.SYNOPSIS
    Capture Aurora UI gallery screenshots through the gallery's offline mode.

.DESCRIPTION
    Runs `gallery --screenshot <dir>`. The gallery is a GUI-subsystem application,
    so it is launched through System.Diagnostics.Process and waited on explicitly:
    unlike console tools, PowerShell does not synchronously wait for GUI binaries
    and $LASTEXITCODE is not reliable for them.

    The gallery's headless mode renders the widget gallery with the normal
    Window::renderToImage pipeline, so no visible window or interactive desktop is
    required. It writes (names defined by the gallery implementation):
        gallery-light.png, gallery-dark.png                    (1x)
        gallery-light@1.5x.png, gallery-dark@1.5x.png          (1.5x)
        gallery-light-hover.png, gallery-dark-hover.png        (hover state)
        gallery-light-focus.png                                (focused input)
        gallery-dialog.png                                     (modal dialog)

    If build/<Preset>/bin/gallery.exe does not exist yet, the script prints the
    contract and the current alternatives and exits 0 (skipped). Use
    -FailIfMissing to turn a missing gallery.exe into an error.

.PARAMETER Preset
    CMake preset whose gallery binary should run: msvc (default) or msvc-release.

.PARAMETER OutDir
    Output directory. Defaults to docs/screenshots. Relative paths are resolved
    against the repository root.

.PARAMETER FailIfMissing
    Exit with code 1 when gallery.exe has not been built yet.

.PARAMETER GalleryArgs
    Additional arguments forwarded to gallery.exe after `--screenshot <dir>`.

.EXAMPLE
    .\scripts\screenshot.ps1

.EXAMPLE
    .\scripts\screenshot.ps1 -Preset msvc-release -OutDir out\shots

.EXAMPLE
    .\scripts\screenshot.ps1 -FailIfMissing
#>
[CmdletBinding()]
param(
    [ValidateSet('msvc', 'msvc-release')]
    [string] $Preset = 'msvc',

    [string] $OutDir = '',

    [switch] $FailIfMissing,

    [string[]] $GalleryArgs = @()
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
$galleryPath = Join-Path -Path $repositoryRoot -ChildPath (Join-Path -Path (Join-Path -Path 'build' -ChildPath $Preset) -ChildPath (Join-Path -Path 'bin' -ChildPath 'gallery.exe'))

if ($OutDir -eq '') {
    $OutDir = Join-Path -Path $repositoryRoot -ChildPath (Join-Path -Path 'docs' -ChildPath 'screenshots')
}
elseif (-not [System.IO.Path]::IsPathRooted($OutDir)) {
    $OutDir = Join-Path -Path $repositoryRoot -ChildPath $OutDir
}
$OutDir = [System.IO.Path]::GetFullPath($OutDir)

if (-not (Test-Path -LiteralPath $galleryPath)) {
    Write-Host ''
    Write-Host 'gallery.exe has not been built, so there is nothing to capture yet.' -ForegroundColor Yellow
    Write-Host ''
    Write-Host 'Offline screenshot contract:'
    Write-Host '  gallery --screenshot <dir>'
    Write-Host '    - renders the widget gallery offscreen (no visible window, no message loop)'
    Write-Host '    - writes light/dark themes at 1x and 1.5x, plus hover/focus/dialog PNGs'
    Write-Host "    - default output directory for this script: $OutDir"
    Write-Host ''
    Write-Host "Expected binary: $galleryPath"
    Write-Host 'Current alternatives:'
    Write-Host '  - run the hello example and capture it with scripts/capture-window.ps1'
    Write-Host '  - call Window::saveScreenshot() / Window::renderToImage() from your own'
    Write-Host '    application or test (works with a hidden window)'
    Write-Host ''
    Write-Host "Build the gallery with: .\scripts\build.ps1 -Preset $Preset"
    Write-Host ''
    if ($FailIfMissing) {
        Exit-WithError "gallery.exe not found: $galleryPath"
    }
    Write-Host 'Skipped (gallery.exe is not built).' -ForegroundColor Yellow
    exit 0
}

if (-not (Test-Path -LiteralPath $OutDir)) {
    Write-Step "creating output directory: $OutDir"
    New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
}

Write-Step "gallery: $galleryPath"
Write-Step "output : $OutDir"

# The gallery is a GUI-subsystem binary. Launch it through a Process object and
# wait on it explicitly instead of relying on $LASTEXITCODE (which PowerShell
# does not reliably set for GUI applications).
$argumentString = '--screenshot "' + $OutDir + '"'
foreach ($extraArgument in $GalleryArgs) {
    $argumentString += ' ' + $extraArgument
}

$startInfo = New-Object System.Diagnostics.ProcessStartInfo
$startInfo.FileName = $galleryPath
$startInfo.Arguments = $argumentString
$startInfo.WorkingDirectory = $repositoryRoot
$startInfo.UseShellExecute = $false

$galleryProcess = $null
$galleryExitCode = 0
try {
    $galleryProcess = [System.Diagnostics.Process]::Start($startInfo)
    $galleryProcess.WaitForExit()
    $galleryExitCode = $galleryProcess.ExitCode
}
catch {
    Exit-WithError "failed to launch gallery.exe: $($_.Exception.Message)"
}
finally {
    if ($null -ne $galleryProcess) {
        $galleryProcess.Dispose()
    }
}

if ($galleryExitCode -ne 0) {
    Exit-WithError "gallery screenshot mode failed (exit code $galleryExitCode)."
}

$pngFiles = @(Get-ChildItem -LiteralPath $OutDir -Filter '*.png' -File -ErrorAction SilentlyContinue)
if ($pngFiles.Count -eq 0) {
    Exit-WithError "gallery reported success but produced no PNG files in '$OutDir'."
}

Write-Host ''
Write-Step "captured $($pngFiles.Count) PNG file(s):"
foreach ($pngFile in $pngFiles) {
    Write-Host ("  " + $pngFile.FullName)
}
exit 0


