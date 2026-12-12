# Aurora UI release gate: build, tests, package, install, security, SBOM.
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild,
    [switch]$SkipInstall,
    [switch]$Repackage
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$buildDir = Join-Path $root "build/$Preset"
. "$PSScriptRoot/release-artifacts.ps1"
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
    Run-Step "build" { cmake --build $buildDir }
}
Run-Step "tests" {
    & "$buildDir/bin/aurora_tests.exe" | Tee-Object -FilePath "$buildDir/unit-results.log"
}
Run-Step "ctest" {
    ctest --test-dir $buildDir --output-on-failure --output-junit "$buildDir/ctest-results.xml"
}
$packageDir = Join-Path $buildDir "package"
$portableDir = Join-Path $root "build/portable-apps"
$reference = $null
if (Test-Path "$buildDir/library-batch.txt") {
    $previous = Get-Content "$buildDir/library-batch.txt" -First 1
    $manifest = "$previous/library-manifest.json"
    if ((Get-Content $manifest -Raw | ConvertFrom-Json).commit -ceq $commit) {
        & "$PSScriptRoot/check-release.ps1" -Manifest $manifest -PackageDir $previous -ExpectedCommit $commit `
            -BuildDir $buildDir -ExpectedKind library
        $reference = "$previous/aurora-ui-$releaseVersion-win64.zip"
    }
}
Run-Step "package" {
    if ($reference -and !$Repackage) {
        Copy-Item -LiteralPath $reference -Destination $packageDir -Force
        Write-Host "Reusing $reference"
    } else { cmake --build $buildDir --target package }
}
$run = "qa-" + [guid]::NewGuid().ToString("N").Substring(0,8)
Run-Step "p14 gate" {
    & "$PSScriptRoot/p14-gate.ps1" -RenderPreset $Preset -SharedBuildDir "build/$run/s" `
        -SharedInstallDir "build/$run/i" -ConsumerBuildRoot "build/$run/c"
}
Run-Step "portable apps" {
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
Run-Step "development tools" {
    & "$PSScriptRoot/package-tools.ps1" -BuildDir $buildDir -OutputDir $portableDir
}

Run-Step "lsp smoke" {
    & (Join-Path $root "scripts/test-lsp.ps1") -Exe (Join-Path $buildDir "bin/aurora_lsp.exe")
}
Run-Step "extension static checks" { & "$PSScriptRoot/test-vscode-extension.ps1" }
Run-Step "schema tools" {
    $schema = (Get-Item "$root/tests/fixtures/designer/*.aurora.schema" | Select-Object -First 1).FullName
    node "$PSScriptRoot/test-ui-tools.js" "$buildDir/bin" $schema "$root/templates" "$root/build"
}
if (-not $SkipInstall) {
    if (!$reference -or $Repackage) {
        $candidate = New-AuroraBatch $buildDir library $commit $null $reference
        $manifest = "$candidate/library-manifest.json"
    }
    $zip = Get-ChildItem (Join-Path $buildDir "package") -Filter "aurora-ui-$releaseVersion-win64.zip" |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($null -eq $zip) {
        throw "package zip not found"
    }
    Run-Step "consumer components" {
        $consumerPrefix = Join-Path $root "build/$run/installed"
        & (Join-Path $root "scripts/install.ps1") -ZipPath $zip.FullName -InstallDir $consumerPrefix -Force -Manifest $manifest -ExpectedCommit $commit
        & (Join-Path $root "scripts/consumer-components.ps1") `
            -InstallDir $consumerPrefix `
            -BuildRoot (Join-Path $root "build/$run/consumers") `
            -Config "Release"
    }
    Run-Step "install" {
        & "$PSScriptRoot/test-install.ps1" -ZipPath $zip.FullName -Manifest $manifest
    }
}
Run-Step "security" { & (Join-Path $root "scripts/security-audit.ps1") -Output "build/security-audit-p8.md" }
Run-Step "docs" { & "$PSScriptRoot/docs-consistency.ps1" -ResultsDir $buildDir }
Run-Step "i18n tool" { & (Join-Path $root "scripts/i18n-tool.ps1") -SelfTest }
Complete-AuroraGate $buildDir release $gate $portableDir $reference
