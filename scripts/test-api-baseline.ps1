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
function Test-RejectedInterface([string]$Path, [string]$Before, [string]$After) {
    $text = [IO.File]::ReadAllText($Path)
    $changed = $text.Replace($Before, $After)
    if ($text -ceq $changed) { throw "mutation did not change $Path" }
    [IO.File]::WriteAllText($Path, $changed)
    try {
        & "$PSScriptRoot/api-baseline.ps1" @check 6>$null
        throw "changed API incorrectly accepted in $Path"
    } catch {
        if ($_.Exception.Message -notlike "public API baseline changed*") { throw }
    } finally {
        [IO.File]::WriteAllText($Path, $text)
    }
}
Test-RejectedInterface "$copy/src/abi/abi.ixx" "aurora_abi_version() noexcept;" "aurora_abi_version(int) noexcept;"
Test-RejectedInterface "$copy/src/app.ixx" "void show();" "void show(int);"
Test-RejectedInterface "$copy/src/models.ixx" "void selectRow(int row" "void selectRow(long row"
Write-Host "API controls passed: UTF-8 LF, BOM CRLF and rejected C ABI, window and model mutations"
