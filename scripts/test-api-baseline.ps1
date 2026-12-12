# Positive line-ending / BOM controls and a negative public-signature control.
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$copy = Join-Path $root ("build/api-" + [guid]::NewGuid().ToString("N").Substring(0,8))
New-Item -ItemType Directory -Path "$copy/src/abi" | Out-Null
Copy-Item "$root/CMakeLists.txt" $copy
$check = @{ SourceRoot = $copy; Baseline = "$root/cmake/api-baseline.txt" }
foreach ($crlf in @($false, $true)) {
    $encoding = [Text.UTF8Encoding]::new($crlf)
    foreach ($file in Get-ChildItem "$root/src" -Recurse -Filter "*.ixx" -File) {
        if ($file.Directory.Name -eq "detail") { continue }
        $target = Join-Path $copy $file.FullName.Substring($root.Length + 1)
        $text = [IO.File]::ReadAllText($file.FullName).Replace("`r`n", "`n")
        if ($crlf) { $text = $text.Replace("`n", "`r`n") }
        [IO.File]::WriteAllText($target, $text, $encoding)
    }
    & "$PSScriptRoot/api-baseline.ps1" @check
}
$file = "$copy/src/abi/abi.ixx"
$text = [IO.File]::ReadAllText($file)
$changed = $text.Replace("aurora_abi_version() noexcept;", "aurora_abi_version(int) noexcept;")
if ($text -ceq $changed) { throw "mutation did not change the signature" }
[IO.File]::WriteAllText($file, $changed)
try {
    & "$PSScriptRoot/api-baseline.ps1" @check 6>$null
    throw "changed API incorrectly accepted"
} catch {
    if ($_.Exception.Message -notlike "public API baseline changed*") { throw }
}
Write-Host "API controls passed: UTF-8 LF, BOM CRLF and rejected signature mutation"
