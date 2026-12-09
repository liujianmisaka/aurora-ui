# P8 automated QA matrix: UIA audits across themes + gallery screenshots.
param(
    [string]$BuildDir = "build/msvc-release",
    [string]$Output = "build/qa-matrix.md"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$bin = Join-Path $BuildDir "bin"
$uia = Join-Path $bin "uia_audit.exe"
$gallery = Join-Path $bin "gallery.exe"
if (-not (Test-Path $uia)) {
    throw "uia_audit.exe not found: $uia"
}

$result = [ordered]@{
    generatedAt = (Get-Date -Format o)
    commit = (git rev-parse HEAD)
    audits = @()
    screenshots = @()
}

$themes = @(
    @{ Name = "light"; Args = @() },
    @{ Name = "dark"; Args = @("--theme", "dark") },
    @{ Name = "high-contrast"; Args = @("--high-contrast") }
)
foreach ($theme in $themes) {
    $console = & $uia @($theme.Args) 2>&1
    $console | Write-Host
    $text = ($console | Out-String)
    if ($text -match '(\d+) checks, (\d+) failures') {
        $result.audits += [ordered]@{
            theme = $theme.Name
            checks = [int]$Matches[1]
            failures = [int]$Matches[2]
        }
    } else {
        throw "could not parse uia_audit output for $($theme.Name)"
    }
}

if (Test-Path $gallery) {
    $screenshotDir = Join-Path $root "build/qa-screenshots"
    Remove-Item -Recurse -Force $screenshotDir -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Path $screenshotDir -Force | Out-Null
    & $gallery --screenshot $screenshotDir 2>&1 | Write-Host
    if ($LASTEXITCODE -eq 0) {
        foreach ($file in Get-ChildItem $screenshotDir -File) {
            $result.screenshots += [ordered]@{
                name = $file.Name
                size = $file.Length
            }
        }
    }
    if ($result.screenshots.Count -eq 0) {
        throw "gallery screenshots were not produced"
    }
}

$lines = @("# Aurora UI QA matrix", "", "commit: $($result.commit)", "")
foreach ($audit in $result.audits) {
    $lines += "- UIA $($audit.theme): $($audit.checks) checks, $($audit.failures) failures"
    if ($audit.failures -ne 0) {
        throw "UIA audit failed for $($audit.theme): $($audit.failures) failures"
    }
}
$lines += "- screenshots: $($result.screenshots.Count)"
$lines | Set-Content -Path $Output -Encoding utf8
$result | ConvertTo-Json -Depth 5 | Set-Content -Path ([System.IO.Path]::ChangeExtension($Output, ".json")) -Encoding utf8
Write-Host "QA matrix written: $Output"
