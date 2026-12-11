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
$versionMatch = Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'VERSION\s+(\d+\.\d+\.\d+)' |
    Select-Object -First 1
if ($null -eq $versionMatch) {
    throw "cannot read project version from CMakeLists.txt"
}
$version = $versionMatch.Matches[0].Groups[1].Value
$gate = [ordered]@{
    preset = $Preset
    version = $version
    commit = (git rev-parse HEAD)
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
Run-Step "tests" { & (Join-Path $buildDir "bin/aurora_tests.exe") }
Run-Step "ctest" { ctest --preset $Preset --output-on-failure }
Run-Step "package" {
    $packageDir = Join-Path $buildDir "package"
    if (Test-Path $packageDir) {
        Remove-Item -Recurse -Force $packageDir
    }
    cmake --build $buildDir --target package
}
Run-Step "p14 gate" { & (Join-Path $root "scripts/p14-gate.ps1") }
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
    $zip = Get-ChildItem (Join-Path $buildDir "package") -Filter "aurora-ui-*-win64.zip" |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($null -eq $zip) {
        throw "package zip not found"
    }
    Run-Step "consumer components" {
        $consumerPrefix = Join-Path $root "build/install-consumers"
        if (Test-Path $consumerPrefix) { Remove-Item -Recurse -Force $consumerPrefix }
        & (Join-Path $root "scripts/install.ps1") -ZipPath $zip.FullName -InstallDir $consumerPrefix -Force
        & (Join-Path $root "scripts/consumer-components.ps1") `
            -InstallDir $consumerPrefix `
            -BuildRoot (Join-Path $root "build/consumer-components-gate") `
            -Config "Release"
    }
    Run-Step "install" { & (Join-Path $root "scripts/test-install.ps1") -ZipPath $zip.FullName }
}
Run-Step "security" { & (Join-Path $root "scripts/security-audit.ps1") -Output "build/security-audit-p8.md" }
Run-Step "docs" { & (Join-Path $root "scripts/docs-consistency.ps1") }
Run-Step "i18n tool" { & (Join-Path $root "scripts/i18n-tool.ps1") -SelfTest }
Run-Step "sbom" { & (Join-Path $root "scripts/sbom.ps1") -Output "build/aurora-sbom.json" }

$artifacts = @()
foreach ($file in Get-ChildItem (Join-Path $buildDir "package") -File) {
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
    version = $version
    commit = $gate.commit
    generatedAt = $gate.finishedAt
    artifacts = $artifacts
    portableArtifacts = $portableArtifacts
}
$manifest | ConvertTo-Json -Depth 5 | Set-Content "build/release-manifest.json" -Encoding utf8
Write-Host "release gate passed: build/release-gate.json"
