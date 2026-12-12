# Aurora UI library gate: the release gate for the library product.
#
# Covers build, tests, install, consumer matrix, API baseline, docs, security,
# SBOM and library package. Application packaging (portable apps, MSIX,
# installers) and signing are intentionally out of scope.
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild,
    [switch]$SharedRunner
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$buildDir = Join-Path $root "build/$Preset"
$startedAt = (Get-Date).ToUniversalTime()
$releaseVersion = & "$PSScriptRoot/release-version.ps1"
$commit = git -C $root rev-parse --verify HEAD
if ($LASTEXITCODE -ne 0 -or $commit -notmatch '^[0-9a-f]{40}$') {
    throw "Cannot identify source commit. Run the gate from a trusted Git checkout."
}
$gate = [ordered]@{
    product = "aurora-ui"
    kind = "library"
    preset = $Preset
    version = $releaseVersion
    commit = $commit
    startedAt = (Get-Date -Format o)
    steps = @()
}

function Run-Step([string]$name, [scriptblock]$action) {
    Write-Host "== $name =="
    & $action
    if ($LASTEXITCODE -ne 0) {
        throw "$name failed with exit code $LASTEXITCODE"
    }
    $script:gate.steps += $name
}

if (-not $SkipBuild) {
    Run-Step "build" { cmake --build --preset $Preset }
}
Run-Step "tests" {
    & "$buildDir/bin/aurora_tests.exe" | Tee-Object -FilePath "$buildDir/unit-results.log"
}
Run-Step "ctest" {
    ctest --test-dir $buildDir --output-on-failure --output-junit "$buildDir/ctest-results.xml"
}
Run-Step "api baseline" {
    & "$PSScriptRoot/api-baseline.ps1"
    & "$PSScriptRoot/test-api-baseline.ps1"
}
Run-Step "visual baseline" { & "$PSScriptRoot/visual-baseline.ps1" -Preset $Preset }
Run-Step "performance" { & "$PSScriptRoot/bench-gate.ps1" -Preset $Preset -SkipBuild -Advisory:$SharedRunner }

$packageDir = Join-Path $buildDir "package"
Run-Step "package" {
    cmake --build $buildDir --target package
}

$installPrefix = Join-Path $buildDir ("stage-" + [guid]::NewGuid().ToString("N").Substring(0,8))
Run-Step "install" { cmake --install $buildDir --prefix $installPrefix }

Run-Step "architecture" {
    python -B "$PSScriptRoot/test-architecture.py"
    if ($LASTEXITCODE -ne 0) { throw "Architecture negative controls failed" }
    python "$PSScriptRoot/architecture.py" --package (Join-Path $packageDir "aurora-ui-$releaseVersion-win64.zip")
    if ($LASTEXITCODE -ne 0) { throw "Architecture or package inventory check failed" }
}
Run-Step "ZIP consumer matrix" {
    $zip = Join-Path $packageDir "aurora-ui-$releaseVersion-win64.zip"
    pwsh -NoProfile -File "$PSScriptRoot/test-zip-consumers.ps1" -ZipPath $zip -Version $releaseVersion
}

Run-Step "install layout" {
    $forbidden = @("aurora_tests.exe", "gallery.exe", "sticky_notes.exe",
        "designer_editor.exe", "aurora_benchmarks.exe")
    foreach ($name in $forbidden) {
        $found = Get-ChildItem $installPrefix -Recurse -File -Filter $name -ErrorAction SilentlyContinue
        if ($null -ne $found) { throw "library install contains test/application artifact: $name" }
    }
    $required = @("lib/cmake/Aurora/AuroraConfig.cmake",
        "include/aurora/src/aurora.ixx",
        "include/aurora/src/abi/abi.ixx",
        "share/doc/Aurora/LICENSE")
    foreach ($relative in $required) {
        if (-not (Test-Path (Join-Path $installPrefix $relative))) {
            throw "library install missing: $relative"
        }
    }
    Write-Host "library install layout ok"
}

Run-Step "docs" { & "$PSScriptRoot/docs-consistency.ps1" -ResultsDir $buildDir }
Run-Step "security" { & (Join-Path $root "scripts/security-audit.ps1") -Output "build/security-audit-p8.md" }
Run-Step "sbom" { & "$PSScriptRoot/sbom.ps1" -Version $releaseVersion -BuildDir $buildDir }

$artifacts = @()
if (Test-Path $packageDir) {
    foreach ($file in Get-ChildItem (Join-Path $buildDir "package") -File -Filter "aurora-ui-$releaseVersion-win64.zip") {
        if ($file.LastWriteTimeUtc -lt $startedAt) {
            continue
        }
        $artifacts += [ordered]@{
            name = $file.Name
            size = $file.Length
            sha256 = (Get-FileHash -Algorithm SHA256 $file.FullName).Hash
        }
    }
}
if ($artifacts.Count -eq 0) {
    throw "library gate produced no package artifact"
}

$gate.finishedAt = (Get-Date -Format o)
$gate.artifacts = $artifacts
$gate | ConvertTo-Json -Depth 5 | Set-Content "build/library-gate.json" -Encoding utf8
$manifest = [ordered]@{
    product = "aurora-ui"
    kind = "library"
    version = $releaseVersion
    commit = $gate.commit
    generatedAt = $gate.finishedAt
    artifacts = $artifacts
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content "build/library-manifest.json" -Encoding utf8
& "$PSScriptRoot/check-release.ps1" -Manifest "build/library-manifest.json" -PackageDir "$buildDir/package" -TestMismatch
Write-Host "library gate passed: build/library-gate.json"
