# P9 API/quality audit:
# - public module files and native-type/void* escape hatches
# - large source/module files
# - doc count consistency
# - optional DLL dependencies in the shared build
param(
    [string]$BuildDir = "build/shared-final",
    [string]$Output = "build/p9-api-audit.md"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$publicModules = Get-ChildItem src -File -Filter *.ixx | Where-Object { $_.Name -ne "internal.ixx" }
$leaks = @()
foreach ($file in $publicModules) {
    $lines = Get-Content $file.FullName
    for ($index = 0; $index -lt $lines.Count; ++$index) {
        if ($lines[$index] -match '(\b(HWND|HANDLE|HINSTANCE|ID2D1\w*|IDWrite\w*|IDXGI\w*|IUnknown)\b|void\s*\*|std::shared_ptr<\s*void\s*>)') {
            if ($lines[$index] -notmatch '^\s*//') {
                $leaks += [ordered]@{
                    file = $file.FullName.Substring($root.Length + 1)
                    line = $index + 1
                    text = $lines[$index].Trim()
                }
            }
        }
    }
}

$large = Get-ChildItem src -Recurse -File -Include *.ixx,*.cpp |
    Sort-Object Length -Descending |
    Select-Object -First 20 |
    ForEach-Object {
        [ordered]@{
            file = $_.FullName.Substring($root.Length + 1)
            bytes = $_.Length
        }
    }

$docCountPattern = '276 用例|277 用例|278 用例|279 用例|2,208 checks|2,217 checks|2,222 checks|CTest 18/18'
$docHits = @()
foreach ($doc in Get-ChildItem docs -File -Filter *.md) {
    $text = Get-Content $doc.FullName -Raw
    if ($text -match $docCountPattern) {
        $docHits += $doc.Name
    }
}

$dependencies = @()
$dll = Join-Path $BuildDir "aurora.dll"
$dumpbin = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Recurse -Filter dumpbin.exe -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match 'Hostx64\\x64' } | Select-Object -First 1
if ((Test-Path $dll) -and ($null -ne $dumpbin)) {
    $dependencies = & $dumpbin.FullName /dependents $dll 2>$null |
        Select-String -Pattern '^\s+\S+\.dll$' |
        ForEach-Object { $_.Line.Trim() } |
        Where-Object { $_ -notmatch 'KERNEL32|MSVCP|VCRUNTIME|api-ms-' }
}

$lines = @("# P9 API / quality audit", "", "generated: $(Get-Date -Format o)", "")
$lines += "## Public native/void* escape hatches ($($leaks.Count))"
foreach ($leak in $leaks) {
    $lines += "- $($leak.file):$($leak.line): $($leak.text)"
}
$lines += ""
$lines += "## Largest source/module files"
foreach ($item in $large) {
    $lines += "- $($item.file): $($item.bytes) bytes"
}
$lines += ""
$lines += "## Docs mentioning test counts"
if ($docHits.Count -eq 0) {
    $lines += "- none"
} else {
    foreach ($doc in $docHits) { $lines += "- $doc" }
}
$lines += ""
$lines += "## Shared build dependencies (excl. CRT)"
if ($dependencies.Count -eq 0) {
    $lines += "- build/shared-final/aurora.dll not present"
} else {
    foreach ($dependency in $dependencies) { $lines += "- $dependency" }
}
$lines | Set-Content -Path $Output -Encoding utf8
Write-Host "API audit written: $Output"
