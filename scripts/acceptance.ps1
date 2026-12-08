# Aurora UI P4 acceptance runner.
#
#   .\scripts\acceptance.ps1 -BuildDir .\build\p0-test
#   .\scripts\acceptance.ps1 -BuildDir .\build\msvc-release -Output .\build\acceptance-report.md
#
# Runs the automated parts of the P4 acceptance matrix on the current machine:
# unit tests, UIA audit, high-contrast audit, system/GPU/DPI report, render
# benchmark and package checks. Narrator/NVDA voice traversal remains manual;
# the report contains the checklist and the interactive command.
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\build\msvc-release'),
    [string]$Output = (Join-Path $PSScriptRoot '..\build\acceptance-report.md')
)

$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$bin = Join-Path $build 'bin'

function Resolve-Tool([string]$name) {
    $path = Join-Path $bin $name
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "tool not found: $path (build the target first)"
    }
    return $path
}

function Run-Capture([string]$label, [string]$exe, [string[]]$arguments = @()) {
    Write-Host "== $label =="
    $output = & $exe @arguments 2>&1 | Out-String
    $code = $LASTEXITCODE
    Write-Host $output
    return [pscustomobject]@{ Label = $label; ExitCode = $code; Output = $output.Trim() }
}

$results = [System.Collections.Generic.List[object]]::new()
$results.Add((Run-Capture 'system_info' (Resolve-Tool 'system_info.exe')))
$results.Add((Run-Capture 'uia_audit' (Resolve-Tool 'uia_audit.exe')))
$normal_screenshot = Join-Path $build 'acceptance-light.png'
$results.Add((Run-Capture 'uia_audit --screenshot (light)' (Resolve-Tool 'uia_audit.exe') @('--screenshot', $normal_screenshot)))
$dark_screenshot = Join-Path $build 'acceptance-dark.png'
$results.Add((Run-Capture 'uia_audit --theme dark' (Resolve-Tool 'uia_audit.exe') @('--theme', 'dark', '--screenshot', $dark_screenshot)))
$contrast_screenshot = Join-Path $build 'acceptance-high-contrast.png'
$results.Add((Run-Capture 'uia_audit --high-contrast' (Resolve-Tool 'uia_audit.exe') @('--high-contrast', '--screenshot', $contrast_screenshot)))
$results.Add((Run-Capture 'render_benchmark' (Resolve-Tool 'render_benchmark.exe')))
$results.Add((Run-Capture 'aurora_tests' (Resolve-Tool 'aurora_tests.exe')))

$failed = @($results | Where-Object { $_.ExitCode -ne 0 })
$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add('# Aurora UI P4 acceptance report')
$lines.Add('')
$lines.Add("Generated: $([DateTime]::UtcNow.ToString('o'))")
$lines.Add("BuildDir: $build")
$lines.Add("High-contrast screenshot: $contrast_screenshot")
$lines.Add("Light screenshot: $normal_screenshot")
$lines.Add("Dark screenshot: $dark_screenshot")
$lines.Add("Automated checks failed: $($failed.Count)")
$lines.Add('')
$lines.Add('## Automated results')
$lines.Add('')
$lines.Add('| Check | Exit code | Result |')
$lines.Add('|---|---|---|')
foreach ($result in $results) {
    $status = if ($result.ExitCode -eq 0) { 'PASS' } else { 'FAIL' }
    $lines.Add("| $($result.Label) | $($result.ExitCode) | $status |")
}
$lines.Add('')
foreach ($result in $results) {
    $lines.Add("### $($result.Label)")
    $lines.Add('')
    $lines.Add('```text')
    $lines.Add($result.Output)
    $lines.Add('```')
    $lines.Add('')
}

$package = Get-ChildItem -LiteralPath (Join-Path $build 'package') -Filter '*.zip' -ErrorAction SilentlyContinue |
    Select-Object -First 1
$lines.Add('## Package')
$lines.Add('')
if ($package) {
    $lines.Add("- package: $($package.FullName)")
    $lines.Add("- size: $([math]::Round($package.Length / 1MB, 2)) MB")
} else {
    $lines.Add('- package: not found (run `cmake --build <build> --target package`)')
}
$lines.Add('')
$lines.Add('## Manual gates')
$lines.Add('')
$lines.Add('| Gate | Command | Status |')
$lines.Add('|---|---|---|')
$lines.Add('| Narrator/NVDA traversal | `uia_audit.exe --interactive` | TODO |')
$lines.Add('| 125/150/200% DPI | Windows display settings + `dpi.render_scale_matrix` | TODO |')
$lines.Add('| Multi-monitor mixed DPI | second monitor / display settings | TODO |')
$lines.Add('| Windows 11 machine | `system_info.exe` | TODO |')
$lines.Add('| GPU adapter binding | `render_benchmark.exe` + `gpu_adapter` smoke | TODO |')
$lines.Add('| Visual D2D/backdrop | `gallery.exe --d2d` / `--dxgi` | TODO |')
$lines.Add('')
$lines.Add('See docs/20-P4-外部验收指南.md for the manual procedure.')

$out_path = [System.IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path (Split-Path -Parent $out_path) -Force | Out-Null
$lines | Set-Content -LiteralPath $out_path -Encoding UTF8
Write-Host "report written: $out_path"

if ($failed.Count -gt 0) {
    exit 1
}
