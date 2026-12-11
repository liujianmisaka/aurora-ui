# Verifies the shared-DLL package: facade consumer + C ABI consumer.
param(
    [Parameter(Mandatory = $true)]
    [string]$InstallDir,
    [string]$BuildRoot = "build/shared-consumers",
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
$install = (Resolve-Path -LiteralPath $InstallDir).Path
$toolchain = (Resolve-Path "cmake/msvc-toolchain.cmake").Path
$bin = Join-Path $install "bin"
if (-not (Test-Path (Join-Path $bin "aurora.dll"))) {
    throw "aurora.dll not found in $bin"
}
$env:PATH = "$bin;$env:PATH"

foreach ($name in @("consumer", "consumer_abi")) {
    $source = Join-Path $root "tests/$name"
    $build = Join-Path $root "$BuildRoot/$name"
    if (Test-Path $build) { Remove-Item -Recurse -Force $build }
    cmake -S $source -B $build -G Ninja `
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
    Write-Host "$name ok (shared)"
}
Write-Host "shared consumers verified against $install"

