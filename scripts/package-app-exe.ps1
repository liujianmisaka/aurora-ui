# Packages an Aurora UI application as a portable, double-clickable EXE folder.
#
# The output is:
#   dist/<App>/<App>.exe
#   dist/<App>/<required VC runtime DLLs>
#   dist/<App>/<WebView2Loader.dll>   (only when the app imports it)
#   dist/<App>/assets/...             (optional -Assets)
#   dist/<App>-win64.zip
#
# This intentionally does not produce a single-file EXE. Aurora remains a
# static library; the only runtime payload is the MSVC CRT and optional
# WebView2Loader, which are copied next to the executable.
param(
    [Parameter(Mandatory = $true)]
    [string]$Target,
    [string]$BuildDir = "build/portable",
    [string]$Config = "Release",
    [string]$OutputDir = "dist",
    [string[]]$Assets = @(),
    [string[]]$SmokeArgs = @(),
    [switch]$SkipBuild,
    [switch]$NoZip
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

function Find-Dumpbin {
    $known = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Recurse -Filter dumpbin.exe -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match "Hostx64\\x64" } |
        Select-Object -First 1 -ExpandProperty FullName
    if ($known) { return $known }
    $cmd = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "dumpbin.exe not found; install Visual Studio C++ tools"
}

function Find-VCRuntimeDir {
    $roots = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Directory -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName "*\VC\Redist\MSVC" }
    $versions = @()
    foreach ($pattern in $roots) {
        $versions += Get-ChildItem $pattern -Directory -ErrorAction SilentlyContinue
    }
    if (-not $versions) { throw "MSVC redistributable directory not found" }
    $latest = $versions | Sort-Object Name -Descending | Select-Object -First 1
    $crt = Get-ChildItem $latest.FullName -Directory -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match "\\x64\\Microsoft\.VC.*\.CRT$" } |
        Select-Object -First 1
    if (-not $crt) { throw "x64 MSVC CRT directory not found under $($latest.FullName)" }
    return $crt.FullName
}

$toolchain = (Resolve-Path "cmake/msvc-toolchain.cmake").Path
if (-not $SkipBuild) {
    $configureArgs = @(
        "-S", ".", "-B", $BuildDir, "-G", "Ninja",
        "-DCMAKE_TOOLCHAIN_FILE=$toolchain",
        "-DCMAKE_BUILD_TYPE=$Config",
        "-DAURORA_BUILD_EXAMPLES=ON",
        "-DAURORA_BUILD_TESTS=OFF",
        "-DAURORA_BUILD_BENCHMARKS=OFF",
        "-DAURORA_BUILD_STRESS_TESTS=OFF",
        "-DAURORA_BUILD_SHARED=OFF"
    )
    cmake @configureArgs
    if ($LASTEXITCODE -ne 0) { throw "configure failed" }
    cmake --build $BuildDir --target $Target
    if ($LASTEXITCODE -ne 0) { throw "build failed: $Target" }
}

$exe = Get-ChildItem $BuildDir -Filter "$Target.exe" -Recurse -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch "CMakeFiles" } |
    Sort-Object LastWriteTime -Descending |
    Select-Object -First 1
if ($null -eq $exe) { throw "executable not found: $Target.exe under $BuildDir" }

$appDir = Join-Path $OutputDir $Target
if (Test-Path $appDir) { Remove-Item -Recurse -Force $appDir }
New-Item -ItemType Directory -Path $appDir -Force | Out-Null
Copy-Item $exe.FullName (Join-Path $appDir $exe.Name)

foreach ($asset in $Assets) {
    if (-not (Test-Path $asset)) { throw "asset not found: $asset" }
    Copy-Item $asset (Join-Path $appDir (Split-Path -Leaf $asset)) -Recurse -Force
}

$dumpbin = Find-Dumpbin
$deps = & $dumpbin /dependents $exe.FullName 2>$null |
    ForEach-Object { $_.Trim() } |
    Where-Object { $_ -match "\.dll$" } |
    ForEach-Object { ($_ -split "\s+")[-1] } |
    Sort-Object -Unique

$systemPattern = "^(kernel32|user32|gdi32|gdiplus|dwmapi|imm32|icu|dwrite|d2d1|d3d11|dxgi|uiautomationcore|msimg32|ole32|oleaut32|shell32|comdlg32|comctl32|uxtheme|windowscodecs|winhttp|ws2_32|winspool|winmm|vfw32|dbghelp|advapi32|rpcrt4|shlwapi|version|ntdll|api-ms-win-.*|ucrtbase|msvcrt)\.dll$"
$vcRuntimePattern = "^(msvcp140.*|vcruntime140.*|concrt140)\.dll$"

$vcDir = $null
$copied = @()
foreach ($dep in $deps) {
    if ($dep -match $systemPattern) { continue }
    if ($dep -match $vcRuntimePattern) {
        if (-not $vcDir) { $vcDir = Find-VCRuntimeDir }
        $source = Join-Path $vcDir $dep
        if (-not (Test-Path $source)) { throw "required VC runtime not found: $dep" }
        Copy-Item $source (Join-Path $appDir $dep) -Force
        $copied += $dep
        continue
    }
    if ($dep -ieq "WebView2Loader.dll") {
        $loader = Get-ChildItem $root -Recurse -Filter WebView2Loader.dll -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match "x64" } |
            Select-Object -First 1 -ExpandProperty FullName
        if (-not $loader) {
            $loader = Get-ChildItem $BuildDir -Recurse -Filter WebView2Loader.dll -ErrorAction SilentlyContinue |
                Select-Object -First 1 -ExpandProperty FullName
        }
        if (-not $loader) { throw "WebView2Loader.dll required but not found in build/package tree" }
        Copy-Item $loader (Join-Path $appDir "WebView2Loader.dll") -Force
        $copied += "WebView2Loader.dll"
        continue
    }
    if ($dep -ieq "aurora.dll") { throw "portable app must not depend on aurora.dll" }
    throw "unexpected non-system dependency: $dep"
}

$readme = @"
$Target portable build
=====================

Run: $Target.exe
Runtime dependencies copied beside the executable: $($copied -join ', ')

Windows system DLLs are supplied by Windows 10/11.
If this app uses WebView2, the Microsoft Edge WebView2 Runtime must be installed
on the target machine (Windows 11 normally includes it).
"@
Set-Content (Join-Path $appDir "README.txt") $readme -Encoding utf8

if ($SmokeArgs.Count -gt 0) {
    $exePath = Join-Path $appDir $exe.Name
    $argLine = ($SmokeArgs | ForEach-Object { '"' + $_ + '"' }) -join " "
    cmd /c "`"$exePath`" $argLine"
    if ($LASTEXITCODE -ne 0) { throw "smoke run failed: exit $LASTEXITCODE" }
}

if (-not $NoZip) {
    $zip = Join-Path $OutputDir "$Target-win64.zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Compress-Archive -Path (Join-Path $appDir "*") -DestinationPath $zip
    Write-Host "packaged: $zip"
}
Write-Host "portable folder: $appDir"
Write-Host "copied runtime: $($copied -join ', ')"
