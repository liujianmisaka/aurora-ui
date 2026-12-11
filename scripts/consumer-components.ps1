# Builds and runs Aurora component consumers against an installed package.
# Verifies module import boundaries and that core/network consumers do not pull
# in the UI/optional DLL set.
param(
    [Parameter(Mandatory = $true)]
    [string]$InstallDir,
    [string]$BuildRoot = (Join-Path (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)) "build/consumer-components"),
    [string]$Config = "Debug"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$install = (Resolve-Path -LiteralPath $InstallDir).Path
$toolchain = (Resolve-Path (Join-Path $root "cmake/msvc-toolchain.cmake")).Path
$dumpbin = $null
$vsRoot = "C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Tools\MSVC"
if (Test-Path $vsRoot) {
    $dumpbin = Get-ChildItem $vsRoot -Recurse -Filter dumpbin.exe -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match "Hostx64\\x64" } |
        Select-Object -First 1 -ExpandProperty FullName
}

function Assert-NoUiDlls([string]$exe) {
    if (-not $dumpbin) { return }
    $deps = & $dumpbin /dependents $exe 2>$null
    foreach ($forbidden in @("d2d1.dll", "d3d11.dll", "dwrite.dll", "uiautomationcore.dll")) {
        if ($deps -match [regex]::Escape($forbidden)) {
            throw "$exe unexpectedly depends on $forbidden"
        }
    }
}

$components = @("consumer_core", "consumer_network", "consumer_ui", "consumer", "consumer_behavior")
foreach ($name in $components) {
    $src = Join-Path $root "tests/$name"
    $build = Join-Path $BuildRoot $name
    if (Test-Path $build) { Remove-Item -Recurse -Force $build }
    cmake -S $src -B $build -G Ninja `
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" `
        -DCMAKE_BUILD_TYPE="$Config" `
        -DCMAKE_PREFIX_PATH="$install"
    if ($LASTEXITCODE -ne 0) { throw "configure failed: $name" }
    cmake --build $build
    if ($LASTEXITCODE -ne 0) { throw "build failed: $name" }
    $exe = Get-ChildItem $build -Filter "$name.exe" -Recurse | Select-Object -First 1
    if ($null -eq $exe) { throw "executable missing: $name" }
    & $exe.FullName
    if ($LASTEXITCODE -ne 0) { throw "run failed: $name (exit $LASTEXITCODE)" }
    if ($name -in @("consumer_core", "consumer_network")) {
        Assert-NoUiDlls $exe.FullName
    }
    Write-Host "$name ok"
}
Write-Host "component consumers verified against $install"
