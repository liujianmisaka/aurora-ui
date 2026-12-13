# Recompile the identical workload in two independent prefixes.
param([Parameter(Mandatory)][string]$Baseline,[Parameter(Mandatory)][string]$Candidate,
    [string]$WorkRoot='build',[ValidateRange(2,60)][int]$Rounds=6,
    [ValidateSet('p24','p25','p26','p27')][string]$BaselinePhase='p24',
    [switch]$IncludeTable)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$work = (New-Item -ItemType Directory (Join-Path $WorkRoot ("perf-"+[guid]::NewGuid().ToString('N').Substring(0,8)))).FullName
Write-Host "Performance root $work"
$archives = [ordered]@{baseline=$Baseline;candidate=$Candidate}
$history = Get-Content "$root/tests/fixtures/sdk-history.json" -Raw | ConvertFrom-Json
$expectedHash = if ($BaselinePhase -eq 'p27') {
    # P27 ON package, docs/78. All 0.8.0 development packages share the same filename.
    '4B0348CD9526ED72F3935A7ACD0E7BBED5EDC4B165A60696C2F1796B653A2346'
} elseif ($BaselinePhase -eq 'p26') {
    # P26 final ON package from docs/76. The earlier 384-entry build is not the baseline.
    '79491364DCBEE2D366350BD0059521D00DA4B5D36980E175CF0D094171814751'
} elseif ($BaselinePhase -eq 'p25') {
    # Measured ON archive in docs/74. Do not accept an arbitrary 0.8.0 ZIP.
    '58D754F44B1AA2D776B9D45940B45AEBF51FB7D81107FB7991C6C10CB1A65441'
} else { $history.p24.sha256 }
if ((Get-FileHash $Baseline).Hash -cne $expectedHash) {throw "expected the frozen $BaselinePhase SDK"}
$tableOption = if ($IncludeTable) {'ON'} else {'OFF'}
$identity = [ordered]@{baselinePhase=$BaselinePhase; rounds=$Rounds; table=$tableOption}
foreach ($key in $archives.Keys) {
    $file = Get-Item -LiteralPath $archives[$key]
    $identity[$key] = (Get-FileHash $file.FullName).Hash
    Write-Host "$key $($file.Name) $($identity[$key])"
    Expand-Archive -LiteralPath $file.FullName -DestinationPath "$work/$key"
    $prefix = "$work/$key/$($file.BaseName)"
    cmake -S "$root/benchmarks/compare/sdk" -B "$work/$key/out" -G Ninja "-DAurora_DIR=$prefix/lib/cmake/Aurora" "-DAURORA_TABLE_BENCH=$tableOption" `
        "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/msvc-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release *> "$work/$key/config.log"
    if ($LASTEXITCODE) {throw "configure $key"}
    cmake --build "$work/$key/out" --parallel 6 *> "$work/$key/build.log"
    if ($LASTEXITCODE) {throw "build $key"}
}
$identity | ConvertTo-Json | Set-Content "$work/identity.json"
$data = @()
foreach ($round in 1..$Rounds) {
    foreach ($scene in 'jump','sequential','repeated','updates') {
        $order = if ($round % 2) {'baseline','candidate'} else {'candidate','baseline'}
        foreach ($key in $order) {
            $result = & "$work/$key/out/scroll.exe" $scene | ConvertFrom-Json
            $expected = if ($scene -eq 'jump') {6384099} else {10167}
            if ($LASTEXITCODE -or $result.checksum -ne $expected) {throw "selection $scene $key"}
            $data += [pscustomobject]@{round=$round;scene=$scene;sdk=$key;scroll_p50_ms=$result.scroll_p50_ms
                scroll_p95_ms=$result.scroll_p95_ms;press_p50_ms=$result.press_p50_ms;press_p95_ms=$result.press_p95_ms
                private_bytes=$result.private_bytes;checksum=$result.checksum}
            Write-Host "$round $scene $key $($result.scroll_p50_ms) $($result.scroll_p95_ms) $($result.private_bytes)"
        }
    }
    $data | Export-Csv "$work/results.csv" -NoTypeInformation
}
foreach ($scene in 'jump','sequential','repeated','updates') {
    foreach ($field in 'scroll_p50_ms','scroll_p95_ms','press_p50_ms','press_p95_ms','private_bytes') {
        $medians = foreach ($key in $archives.Keys) {
            $x = @($data | Where-Object {$_.scene -eq $scene -and $_.sdk -eq $key} | ForEach-Object {$_.$field} | Sort-Object)
            ($x[[Math]::Floor(($Rounds-1)/2)] + $x[[Math]::Floor($Rounds/2)])/2
        }
        $ratio = [math]::Round(($medians[1]/$medians[0]-1)*100,2)
        Write-Host "Median $scene $field $medians change=$ratio%"
        if ($ratio -gt 10) {Write-Warning "Repeat and investigate $scene $field"}
    }
}

if (!$IncludeTable) { return }

# Keep real TableView timings separate from the unchanged 200-cell grid.
$measurements = [Collections.Generic.List[object]]::new()
foreach ($round in 1..$Rounds) {
    $order = if ($round % 2) {'baseline','candidate'} else {'candidate','baseline'}
    foreach ($columns in 8,30) {
        foreach ($scene in 'single','native','outside','scroll','jump','selection','delegate','static') {
            $checks = @{}
            foreach ($key in $order) {
                $result = & "$work/$key/out/table.exe" $columns $scene | ConvertFrom-Json
                if ($LASTEXITCODE -or $result.scene -ne $scene -or $result.columns -ne $columns) {
                    throw "table $columns $scene $key exit $LASTEXITCODE"
                }
                $checks[$key] = $result.checksum
                if ($scene -eq 'outside' -and ($result.reads -or $result.paints)) {throw "unexpected offscreen paint $key"}
                if ($scene -eq 'single' -and $key -eq 'candidate') {
                    $expected = (0..($columns-1) | ForEach-Object { "6/$_" }) -join ' '
                    if ($result.cells -cne $expected -or $result.headers) {throw "single row overdraw: $($result.cells)"}
                }
                if ($scene -eq 'native' -and $key -eq 'candidate') {
                    $bounds = $result.dirty.Split(' ')
                    $top = [double]$bounds[1]
                    $bottom = $top + [double]$bounds[3]
                    if ($top -gt 176 -or $bottom -lt 200 -or $result.headers) {throw "bad native damage $($result.dirty)"}
                    $expected = foreach ($row in 0..24) {
                        if (32 + $row*24 -lt $bottom -and 56 + $row*24 -gt $top) {
                            0..($columns-1) | ForEach-Object { "$row/$_" }
                        }
                    }
                    if ($result.cells -cne ($expected -join ' ')) {throw "bad native reads for $($result.dirty)"}
                }
                $result | Add-Member -NotePropertyMembers @{sdk=$key; round=$round}
                $measurements.Add($result)
            }
            if ($checks.baseline -ne $checks.candidate) {throw "table state $columns $scene"}
        }
    }
    $measurements | Export-Csv "$work/table.csv" -NoTypeInformation
    Write-Host "Table round $round verified"
}

foreach ($group in ($measurements | Group-Object columns,scene)) {
    foreach ($field in 'p50_ms','p95_ms','private_bytes') {
        $medians = foreach ($key in $archives.Keys) {
            $x = @($group.Group | Where-Object sdk -eq $key | ForEach-Object {$_.$field} | Sort-Object)
            ($x[[Math]::Floor(($Rounds-1)/2)] + $x[[Math]::Floor($Rounds/2)])/2
        }
        Write-Host "Table median $($group.Name) $field $medians"
        if ($group.Group[0].scene -ne 'outside' -and $medians[1] -gt 1.1*$medians[0]) {
            Write-Warning "Repeat and investigate $($group.Name) $field"
        }
    }
}
