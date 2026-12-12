# Run Release binaries in rotating order, without installing frameworks.
param(
    [string]$Build = 'build/p24/compare',
    [Parameter(Mandatory)][string]$Qt,
    [ValidateRange(1, 60)][int]$Rounds = 6
)
$ErrorActionPreference = 'Stop'
$bin = Join-Path (Resolve-Path $Build) 'bin'
$qtRoot = (Resolve-Path $Qt).Path
$programs = 'aurora', 'qt', 'mfc'
$previousPath = $env:PATH
$previousPlugins = $env:QT_PLUGIN_PATH
$env:PATH = "$qtRoot/bin;$previousPath"
$env:QT_PLUGIN_PATH = "$qtRoot/plugins"
$entries = [System.Collections.Generic.List[object]]::new()
try {
    for ($round = 0; $round -lt $Rounds; ++$round) {
        for ($i = 0; $i -lt $programs.Length; ++$i) {
            $name = $programs[($round + $i) % $programs.Length]
            $exe = Get-Item "$bin/compare_$name.exe"
            $output = & $exe.FullName
            if ($LASTEXITCODE -ne 0) { throw "$name failed ($LASTEXITCODE)" }
            $entry = $output | ConvertFrom-Json
            if (!$entry -or $entry.framework -ne $name -or $entry.checksum -ne 6384099) {
                throw "Incorrect selection or response from $name"
            }
            $files = @($exe)
            if ($name -eq 'qt') {
                foreach ($file in 'bin/Qt6Core.dll','bin/Qt6Gui.dll','bin/Qt6Widgets.dll','plugins/platforms/qwindows.dll') {
                    $files += Get-Item (Join-Path $qtRoot $file)
                }
            } elseif ($name -eq 'mfc') {
                $files += Get-Item "$env:windir/System32/mfc140u.dll"
            }
            $entry | Add-Member -NotePropertyMembers @{
                round = $round + 1
                exe_bytes = $exe.Length
                framework_and_exe_bytes = ($files | Measure-Object Length -Sum).Sum
                source_lines = (Get-Content "$PSScriptRoot/../benchmarks/compare/$name.cpp").Count
            }
            $entries.Add($entry)
            Write-Host "$($round + 1) $output"
        }
    }
    $entries | ConvertTo-Json -Depth 4 -AsArray | Set-Content "$Build/desktop-runs.json" -Encoding utf8
    $report = foreach ($name in $programs) {
        $runs = @($entries | Where-Object framework -eq $name)
        $result = [ordered]@{framework=$runs[0].framework}
        foreach ($metric in 'first_ms','scroll_p50_ms','scroll_p95_ms','press_p50_ms','press_p95_ms',
                            'private_bytes','exe_bytes','framework_and_exe_bytes','source_lines') {
            $values = @($runs | ForEach-Object { $_.$metric } | Sort-Object)
            $lo = [int][Math]::Floor(($Rounds - 1) / 2)
            $hi = [int][Math]::Floor($Rounds / 2)
            $result[$metric] = ($values[$lo] + $values[$hi]) / 2
        }
        [pscustomobject]$result
    }
    $report | ConvertTo-Json -Depth 4 -AsArray | Set-Content "$Build/desktop-medians.json" -Encoding utf8
    $report | Format-Table
} finally {
    $env:PATH = $previousPath
    $env:QT_PLUGIN_PATH = $previousPlugins
}
