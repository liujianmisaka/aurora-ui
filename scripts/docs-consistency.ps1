# Checks that user-facing docs use the current test/CTest counts.
param(
    [string]$ExpectedTests = "296 用例 / 2,509 checks",
    [string]$ExpectedCtest = "CTest 18/18"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$files = @(Get-Item README.md) + @(Get-ChildItem docs -Recurse -File -Filter *.md | Where-Object { $_.FullName -notmatch "[\\/]archive[\\/]" })
$stalePatterns = @(
    "278 用例 / 2,217 checks",
    "278 用例 / 2217 checks",
    "261 用例 / 2,110 checks",
    "276 用例 / 2,208 checks",
    "CTest 17/17",
    "14/14 CTest"
)
$failures = @()
foreach ($file in $files) {
    $text = Get-Content $file.FullName -Raw
    foreach ($pattern in $stalePatterns) {
        if ($text.Contains($pattern)) {
            $failures += "$($file.FullName): stale count '$pattern'"
        }
    }
    if ($text -match '\\n\| \[docs/') {
        $failures += "$($file.FullName): literal \\n in docs table"
    }
}
if (-not ((Get-Content README.md -Raw) -match '296 用例 / 2,?509 checks')) {
    $failures += "README.md: missing current test count '$ExpectedTests'"
}
if (-not (Get-Content README.md -Raw).Contains($ExpectedCtest)) {
    $failures += "README.md: missing current CTest count '$ExpectedCtest'"
}
if ($failures.Count -gt 0) {
    $failures | ForEach-Object { Write-Error $_ }
    exit 1
}
Write-Host "docs consistency ok: $ExpectedTests; $ExpectedCtest"




























