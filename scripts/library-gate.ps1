# Aurora UI library gate: the release gate for the library product.
#
# Covers build, tests, install, consumer matrix, API baseline, docs, security,
# SBOM and library package. Application packaging (portable apps, MSIX,
# installers) and signing are intentionally out of scope.
param(
    [string]$Preset = "msvc-release",
    [switch]$SkipBuild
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
$suffixMatch = Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'AURORA_VERSION_SUFFIX\s+"([^"]*)"' |
    Select-Object -First 1
$releaseVersion = if ($null -ne $suffixMatch) { $version + $suffixMatch.Matches[0].Groups[1].Value } else { $version }
$gate = [ordered]@{
    product = "aurora-ui"
    kind = "library"
    preset = $Preset
    version = $releaseVersion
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
Run-Step "api baseline" { & (Join-Path $root "scripts/api-baseline.ps1") }

$packageDir = Join-Path $buildDir "package"
Run-Step "package" {
    if (Test-Path $packageDir) {
        Remove-Item -Recurse -Force $packageDir
    }
    cmake --build $buildDir --target package
}

$installPrefix = Join-Path $root "build/p17-install"
Run-Step "install" {
    if (Test-Path $installPrefix) {
        Remove-Item -Recurse -Force $installPrefix
    }
    cmake --install $buildDir --prefix $installPrefix
}

Run-Step "consumer matrix" {
    $toolchain = Join-Path $root "cmake/msvc-toolchain.cmake"
    foreach ($name in @("consumer_minimal", "consumer_components", "consumer_abi")) {
        $source = Join-Path $root "tests/$name"
        $consumerBuild = Join-Path $root "build/p17-$name"
        if (Test-Path $consumerBuild) {
            Remove-Item -Recurse -Force $consumerBuild
        }
        cmake -S $source -B $consumerBuild -G Ninja `
            -DCMAKE_TOOLCHAIN_FILE="$toolchain" `
            -DCMAKE_BUILD_TYPE=Release `
            -DCMAKE_PREFIX_PATH="$installPrefix"
        if ($LASTEXITCODE -ne 0) { throw "configure failed: $name" }
        cmake --build $consumerBuild
        if ($LASTEXITCODE -ne 0) { throw "build failed: $name" }
        $exe = Join-Path $consumerBuild "$name.exe"
        if (-not (Test-Path $exe)) { throw "consumer executable missing: $name" }
        & $exe
        if ($LASTEXITCODE -ne 0) { throw "run failed: $name (exit $LASTEXITCODE)" }
        Write-Host "$name ok"
    }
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

Run-Step "docs" { & (Join-Path $root "scripts/docs-consistency.ps1") }
Run-Step "security" { & (Join-Path $root "scripts/security-audit.ps1") -Output "build/security-audit-p8.md" }
Run-Step "sbom" { & (Join-Path $root "scripts/sbom.ps1") -Output "build/aurora-sbom.json" }

$artifacts = @()
if (Test-Path $packageDir) {
    foreach ($file in Get-ChildItem $packageDir -File) {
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
Write-Host "library gate passed: build/library-gate.json"
