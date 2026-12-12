# Aurora UI release gate: build, tests, package, install, security, SBOM.
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild,
    [switch]$SkipInstall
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
Run-Step "package" {
    $packageDir = Join-Path $buildDir "package"
    cmake --build $buildDir --target package
}
$run = "qa-" + [guid]::NewGuid().ToString("N").Substring(0,8)
Run-Step "p14 gate" {
    & "$PSScriptRoot/p14-gate.ps1" -RenderPreset $Preset -SharedBuildDir "build/$run/s" `
        -SharedInstallDir "build/$run/i" -ConsumerBuildRoot "build/$run/c"
}
Run-Step "portable apps" {
    $portableDir = Join-Path $root "build/portable-apps"
    & (Join-Path $root "scripts/package-app-exe.ps1") `
        -Target gallery `
        -BuildDir $buildDir `
        -OutputDir $portableDir `
        -Config "Release" `
        -SkipBuild
    & (Join-Path $root "scripts/package-app-exe.ps1") `
        -Target sticky_notes `
        -BuildDir $buildDir `
        -OutputDir $portableDir `
        -Config "Release" `
        -SkipBuild `
        -SmokeArgs "--self-test"
}
Run-Step "lsp smoke" {
    & (Join-Path $root "scripts/test-lsp.ps1") -Exe (Join-Path $buildDir "bin/aurora_lsp.exe")
}
if (-not $SkipInstall) {
    $zip = Get-ChildItem (Join-Path $buildDir "package") -Filter "aurora-ui-$releaseVersion-win64.zip" |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($null -eq $zip) {
        throw "package zip not found"
    }
    Run-Step "consumer components" {
        $consumerPrefix = Join-Path $root "build/$run/installed"
        & (Join-Path $root "scripts/install.ps1") -ZipPath $zip.FullName -InstallDir $consumerPrefix -Force
        & (Join-Path $root "scripts/consumer-components.ps1") `
            -InstallDir $consumerPrefix `
            -BuildRoot (Join-Path $root "build/$run/consumers") `
            -Config "Release"
    }
    Run-Step "install" {
        $prefix = Join-Path $env:LOCALAPPDATA ("Programs/AuroraUI-Test-" + [guid]::NewGuid().ToString("N"))
        & "$PSScriptRoot/test-install.ps1" -ZipPath $zip.FullName -Prefix $prefix
    }
}
Run-Step "security" { & (Join-Path $root "scripts/security-audit.ps1") -Output "build/security-audit-p8.md" }
Run-Step "docs" { & "$PSScriptRoot/docs-consistency.ps1" -ResultsDir $buildDir }
Run-Step "i18n tool" { & (Join-Path $root "scripts/i18n-tool.ps1") -SelfTest }
Run-Step "sbom" { & "$PSScriptRoot/sbom.ps1" -Version $releaseVersion -BuildDir $buildDir }

$artifacts = @()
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
$portableArtifacts = @()
$portableDir = Join-Path $root "build/portable-apps"
if (Test-Path $portableDir) {
    foreach ($file in Get-ChildItem $portableDir -File -Filter "*.zip") {
        if ($file.LastWriteTimeUtc -lt $startedAt) {
            continue
        }
        $portableArtifacts += [ordered]@{
            name = $file.Name
            size = $file.Length
            sha256 = (Get-FileHash -Algorithm SHA256 $file.FullName).Hash
        }
    }
}
if ($artifacts.Count -eq 0) {
    throw "release gate produced no artifacts"
}
$gate.finishedAt = (Get-Date -Format o)
$gate.artifacts = $artifacts
$gate.portableArtifacts = $portableArtifacts
$gate | ConvertTo-Json -Depth 5 | Set-Content "build/release-gate.json" -Encoding utf8

$manifest = [ordered]@{
    product = "aurora-ui"
    version = $releaseVersion
    commit = $gate.commit
    generatedAt = $gate.finishedAt
    artifacts = $artifacts
    portableArtifacts = $portableArtifacts
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content "build/release-manifest.json" -Encoding utf8
& "$PSScriptRoot/check-release.ps1" -Manifest "build/release-manifest.json" -PackageDir "$buildDir/package" -TestMismatch
Write-Host "release gate passed: build/release-gate.json"
