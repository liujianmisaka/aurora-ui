# Static security/compliance audit for the Aurora UI repository.
param(
    [string]$Output = "build/security-audit.md"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$failures = [System.Collections.Generic.List[string]]::new()
$checks = [System.Collections.Generic.List[string]]::new()

$hpp = Get-ChildItem -Recurse -File -Filter *.hpp -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch '\\build\\' }
if ($hpp.Count -eq 0) {
    $checks.Add("PASS: no .hpp files")
} else {
    $checks.Add("FAIL: found $($hpp.Count) .hpp file(s)")
    $failures.Add("header files present")
}

$unsafePatterns = @('\bstrcpy\s*\(', '\bstrcat\s*\(', '\bgets\s*\(', '\bsprintf\s*\(', '\bscanf\s*\(')
$unsafeHits = @()
Get-ChildItem -Recurse -File -Include *.cpp, *.ixx, *.h -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch '\\build\\' -and $_.FullName -notmatch '\\third_party\\' } |
    ForEach-Object {
        foreach ($pattern in $unsafePatterns) {
            $matches = Select-String -Path $_.FullName -Pattern $pattern -ErrorAction SilentlyContinue
            foreach ($match in $matches) {
                $unsafeHits += "$($_.FullName):$($match.LineNumber):$($match.Line.Trim())"
            }
        }
    }
if ($unsafeHits.Count -eq 0) {
    $checks.Add("PASS: no banned unsafe C string APIs")
} else {
    $checks.Add("WARN: $($unsafeHits.Count) unsafe API hit(s)")
    $failures.Add("unsafe C string APIs")
}

$sourceFiles = Get-ChildItem -Recurse -File -Include *.cpp, *.ixx, *.h -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch '\\build\\' -and $_.FullName -notmatch '\\third_party\\' }
$checks.Add("INFO: scanned $($sourceFiles.Count) source file(s)")

$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add("# Aurora UI security audit")
$lines.Add("")
$lines.Add("Generated: $(Get-Date -Format o)")
$lines.Add("")
foreach ($check in $checks) {
    $lines.Add("- $check")
}
if ($unsafeHits.Count -gt 0) {
    $lines.Add("")
    $lines.Add("## Unsafe API hits")
    foreach ($hit in $unsafeHits) {
        $lines.Add("- " + $hit)
    }
}
$lines.Add("")
$lines.Add("Failures: $($failures.Count)")
New-Item -ItemType Directory -Path (Split-Path -Parent $Output) -Force | Out-Null
Set-Content -Path $Output -Value $lines -Encoding utf8
Write-Host "security audit written: $Output"
if ($failures.Count -gt 0) {
    exit 1
}
