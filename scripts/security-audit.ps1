# Static security/compliance audit for the Aurora UI repository.
param(
    [string]$Output = "build/security-audit.md"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$failures = [System.Collections.Generic.List[string]]::new()
$checks = [System.Collections.Generic.List[string]]::new()

# Exclude generated output relative to the checkout. A checkout itself may
# legitimately live in a parent directory called "build" (local CI).
$files = @(
    Get-ChildItem -LiteralPath $root -File
    foreach ($dir in Get-ChildItem -LiteralPath $root -Directory) {
        if ($dir.Name -in @("build","dist","third_party",".git") -or $dir.Name -like "dist-*") { continue }
        Get-ChildItem -LiteralPath $dir.FullName -File -Recurse |
            Where-Object { $_.FullName.Substring($root.Length+1) -notmatch '(^|[\\/])(build|third_party)[\\/]' }
    }
)
$hpp = @($files | Where-Object { $_.Extension -eq ".hpp" })
if ($hpp.Count -eq 0) {
    $checks.Add("PASS: no .hpp files")
} else {
    $checks.Add("FAIL: found $($hpp.Count) .hpp file(s)")
    $failures.Add("header files present")
}

$unsafePatterns = @('\bstrcpy\s*\(', '\bstrcat\s*\(', '\bgets\s*\(', '\bsprintf\s*\(', '\bscanf\s*\(')
$unsafeHits = @()
$sourceFiles = @($files | Where-Object { $_.Extension -in @(".cpp",".ixx",".h",".inc") })
if (!$sourceFiles.Count -or $sourceFiles.FullName -notcontains (Join-Path $root "src/aurora.ixx")) {
    throw "Source inventory is empty or incomplete"
}
foreach ($file in $sourceFiles) {
    foreach ($hit in Select-String -LiteralPath $file.FullName -Pattern $unsafePatterns) {
        $relative = $file.FullName.Substring($root.Length+1)
        $unsafeHits += "{0}:{1}:{2}" -f $relative, $hit.LineNumber, $hit.Line.Trim()
    }
}
if ($unsafeHits.Count -eq 0) {
    $checks.Add("PASS: no banned unsafe C string APIs")
} else {
    $checks.Add("WARN: $($unsafeHits.Count) unsafe API hit(s)")
    $failures.Add("unsafe C string APIs")
}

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
